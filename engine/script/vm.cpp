#include "script/vm.h"

#include <climits>
#include <cstring>

// Semantik nach silver-reversing-sct docs/sct/code.md und format.md (nur gelesen), eigene Befunde und offene
// Punkte in docs/module-vm.md.

namespace silver {
namespace {

int32_t wrap(int64_t v) {
    return int32_t(uint32_t(uint64_t(v)));
}

}  // namespace

ScriptVm::ScriptVm(GameApi& api, GameVars& vars) : api_(api), vars_(vars) {}

void ScriptVm::load(const ScriptFile& file, const std::string& room, const std::string& level) {
    file_ = &file;
    room_ = room;
    level_ = level;
    pending_ = Thread();
    data_.assign(file.data_words(), 0);
    if (!data_.empty()) std::memcpy(data_.data(), file.data.data(), data_.size() * 4);
    // Verweise 0xc0: das Datenwort trägt eine Datenwortnummer, im Original nach dem Laden ein Zeiger.
    for (uint32_t w : file.data_links) data_[w] = data_address(uint32_t(data_[w]));
    // Gebiet und Raum als Zeichenketten hinter die Daten, CURRENT_LEVEL und CURRENT_SCENE zeigen darauf.
    auto append = [&](const std::string& s) {
        uint32_t word = uint32_t(data_.size());
        size_t words = s.size() / 4 + 1;
        data_.resize(data_.size() + words, 0);
        std::memcpy(reinterpret_cast<uint8_t*>(data_.data() + word), s.data(), s.size());
        return data_address(word);
    };
    vars_.set_global(GameVars::kCurrentLevel, append(level));
    vars_.set_global(GameVars::kCurrentScene, append(room.substr(room.find('/') + 1)));
}

ScriptVm::Status ScriptVm::enter() {
    pending_ = Thread();
    vars_.set_global(GameVars::kScriptTime, 0);
    if (!file_ || file_->scripts.empty()) return Status::Idle;
    return start(pending_, 0, true);
}

ScriptVm::Status ScriptVm::tick(int32_t time_step) {
    vars_.set_global(GameVars::kScriptTime, wrap(int64_t(vars_.global(GameVars::kScriptTime)) + time_step));
    if (waiting()) return execute(pending_, true);
    if (!file_ || file_->scripts.size() < 2) return Status::Idle;
    return start(pending_, 1, true);
}

ScriptVm::Status ScriptVm::leave() {
    pending_ = Thread();
    Status st = Status::Idle;
    if (file_ && file_->scripts.size() >= 3) {
        Thread t;
        st = start(t, 2, false);
    }
    // gamevar.c zu room_timer (gleiche Lage wie script_time): "reset when leaving room".
    vars_.set_global(GameVars::kScriptTime, 0);
    return st;
}

ScriptVm::Status ScriptVm::run(uint32_t script) {
    if (!file_) return Status::Idle;
    Thread t;
    return start(t, script, false);
}

ScriptVm::Status ScriptVm::start(Thread& t, uint32_t script, bool allow_wait) {
    t = Thread();
    ++stats_.runs;
    push_script(t, script);
    return execute(t, allow_wait);
}

void ScriptVm::push_script(Thread& t, uint32_t script) {
    if (script >= file_->scripts.size()) {
        ++stats_.bad_script;
        return;
    }
    if (t.depth >= kMaxScriptDepth) {
        ++stats_.depth_limits;
        return;
    }
    Frame f;
    f.body = &file_->scripts[script].body;
    f.kind = FrameKind::Script;
    f.script = int32_t(script);
    t.frames.push_back(f);
    ++t.depth;
}

int32_t ScriptVm::current_script(const Thread& t) const {
    for (size_t i = t.frames.size(); i-- > 0;)
        if (t.frames[i].kind == FrameKind::Script) return t.frames[i].script;
    return -1;
}

ScriptVm::Status ScriptVm::execute(Thread& t, bool allow_wait) {
    uint64_t steps = 0;
    while (!t.frames.empty()) {
        if (++steps > kMaxSteps) {
            ++stats_.aborted;
            t = Thread();
            return Status::Aborted;
        }
        Frame& f = t.frames.back();
        if (f.pc >= f.body->size()) {
            finish_frame(t);
            continue;
        }
        const ScriptStmt& s = (*f.body)[f.pc];
        ++stats_.statements;
        auto push = [&](FrameKind kind, size_t pc, const ScriptStmt* loop) {
            Frame g;
            g.body = &s.body;
            g.pc = pc;
            g.kind = kind;
            g.loop = loop;
            g.iterations = loop ? 1 : 0;
            t.frames.push_back(g);
        };
        switch (s.kind) {
            case ScriptStmtKind::Block:
                ++f.pc;
                push(FrameKind::Block, 0, nullptr);
                break;
            case ScriptStmtKind::If: {
                bool c = eval(s.expr) != 0;
                Frame& g = t.frames.back();
                g.last_if = c ? 1 : 0;
                ++g.pc;
                if (c) push(FrameKind::If, 0, nullptr);
                break;
            }
            case ScriptStmtKind::Else: {
                // Else gehört zur letzten If-Anweisung im selben Block, auch wenn dazwischen noch etwas steht
                // (la_conec.sct, steproom.sct; vermutet).
                bool run_else = f.last_if == 0;
                if (f.last_if < 0) ++stats_.else_without_if;
                f.last_if = -1;
                ++f.pc;
                if (run_else) push(FrameKind::If, 0, nullptr);
                break;
            }
            case ScriptStmtKind::Return:
                do_return(t);
                break;
            case ScriptStmtKind::While: {
                bool c = eval(s.expr) != 0;
                ++t.frames.back().pc;
                if (c) push(FrameKind::While, 0, &s);
                break;
            }
            case ScriptStmtKind::Break:
                do_break(t);
                break;
            case ScriptStmtKind::Switch: {
                int32_t v = eval(s.expr);
                ++t.frames.back().pc;
                int32_t target = -1;
                for (const ScriptCase& c : s.cases)
                    if (c.value == v) {
                        target = int32_t(c.stmt);
                        break;
                    }
                if (target < 0) target = s.default_stmt;
                if (target >= 0) push(FrameKind::Switch, size_t(target), nullptr);
                break;
            }
            case ScriptStmtKind::RunScript:
                ++f.pc;
                push_script(t, s.script);
                break;
            case ScriptStmtKind::Call: {
                wait_requested_ = false;
                calling_script_ = current_script(t);
                call(s.target);
                bool wait = wait_requested_;
                wait_requested_ = false;
                if (wait && allow_wait) {
                    ++stats_.waits;
                    return Status::Waiting;  // pc bleibt: der Aufruf wird im nächsten Takt wiederholt
                }
                ++t.frames.back().pc;
                break;
            }
            case ScriptStmtKind::Assign:
                calling_script_ = current_script(t);
                assign(s);
                ++t.frames.back().pc;
                break;
        }
    }
    return Status::Done;
}

void ScriptVm::finish_frame(Thread& t) {
    Frame f = t.frames.back();
    t.frames.pop_back();
    if (f.kind == FrameKind::Script) --t.depth;
    if (f.kind != FrameKind::While) return;
    if (f.iterations >= kMaxWhileIterations) {
        ++stats_.while_limits;
        return;
    }
    if (eval(f.loop->expr) != 0) {
        f.pc = 0;
        f.last_if = -1;
        ++f.iterations;
        t.frames.push_back(f);
    }
}

void ScriptVm::do_break(Thread& t) {
    // Nächstes while oder switch innerhalb des laufenden Skripts verlassen.
    for (size_t i = t.frames.size(); i-- > 0;) {
        FrameKind k = t.frames[i].kind;
        if (k == FrameKind::Script) break;
        if (k == FrameKind::While || k == FrameKind::Switch) {
            t.frames.resize(i);
            return;
        }
    }
    ++stats_.stray_break;
    ++t.frames.back().pc;
}

void ScriptVm::do_return(Thread& t) {
    while (!t.frames.empty()) {
        FrameKind k = t.frames.back().kind;
        t.frames.pop_back();
        if (k == FrameKind::Script) {
            --t.depth;
            return;
        }
    }
}

int32_t ScriptVm::eval(const ScriptExpr& e) {
    // Lesereihenfolge ohne Vorrang (silver-sct). In allen Dateien kommen nur Folgen vor, bei denen das dasselbe
    // ergibt wie C-Vorrang (eigener Befund, docs/module-vm.md).
    int32_t acc = 0;
    bool have = false;
    const ScriptExprItem* op = nullptr;
    for (const ScriptExprItem& it : e.items) {
        int32_t v;
        switch (it.kind) {
            case ScriptItemKind::Arith:
            case ScriptItemKind::Compare:
                op = &it;
                continue;
            case ScriptItemKind::Logic: {
                bool l = acc != 0;
                if (it.value == 0)
                    acc = (l && eval(it.rhs[0]) != 0) ? 1 : 0;
                else
                    acc = (l || eval(it.rhs[0]) != 0) ? 1 : 0;
                have = true;
                op = nullptr;
                continue;
            }
            case ScriptItemKind::Int:
                v = it.value;
                break;
            case ScriptItemKind::Operand:
            default:
                v = operand(it.operand);
                break;
        }
        if (!have || !op) {
            acc = v;
            have = true;
            continue;
        }
        if (op->kind == ScriptItemKind::Arith) {
            switch (op->value) {
                case 1:
                    acc = wrap(int64_t(acc) + v);
                    break;
                case 2:
                    acc = wrap(int64_t(acc) - v);
                    break;
                case 3:
                    acc = wrap(int64_t(acc) * v);
                    break;
                case 4:
                case 5:
                    if (v == 0) {
                        ++stats_.div_zero;
                        acc = 0;
                    } else if (acc == INT_MIN && v == -1) {
                        acc = op->value == 4 ? INT_MIN : 0;
                    } else {
                        acc = op->value == 4 ? acc / v : acc % v;
                    }
                    break;
                case 6:
                    acc = acc | v;
                    break;
                case 7:
                    acc = acc & v;
                    break;
                default:
                    break;
            }
        } else {
            bool r = false;
            switch (op->value) {
                case 0:
                    r = acc <= v;
                    break;
                case 1:
                    r = acc >= v;
                    break;
                case 2:
                    r = acc == v;
                    break;
                case 3:
                    r = acc != v;
                    break;
                case 4:
                    r = acc < v;
                    break;
                case 5:
                    r = acc > v;
                    break;
                default:
                    break;
            }
            acc = r ? 1 : 0;
        }
        op = nullptr;
    }
    return acc;
}

bool ScriptVm::data_index(int64_t word, uint32_t& out) const {
    if (word < 0 || word >= int64_t(data_.size())) {
        ++stats_.bad_data;
        return false;
    }
    out = uint32_t(word);
    return true;
}

int32_t ScriptVm::operand(const ScriptOperand& o) {
    int32_t v = 0;
    switch (o.kind) {
        case ScriptOperandKind::GameVar:
            if (!vars_.get(o.value, o.a, o.b, room_, level_, v)) ++stats_.bad_game_var;
            break;
        case ScriptOperandKind::Call:
            v = call(o);
            break;
        case ScriptOperandKind::Index: {
            uint32_t w;
            if (data_index(int64_t(o.value) + eval(o.args[0]), w)) v = data_[w];
            break;
        }
        case ScriptOperandKind::Var:
            v = data_var(o.value);
            break;
        case ScriptOperandKind::AddrOf:
            v = data_address(o.value);
            break;
        case ScriptOperandKind::FuncRef:
            v = kFuncRefBase + int32_t(o.value);
            break;
    }
    if (o.negated) v = v == 0 ? 1 : 0;
    return v;
}

int32_t ScriptVm::call(uint32_t function, const int32_t* args, size_t argc) {
    ScriptVm* outer = api_.vm_;
    api_.vm_ = this;
    const int32_t r = call_game_function(api_, function, args, argc);
    api_.vm_ = outer;
    return r;
}

int32_t ScriptVm::call(const ScriptOperand& o) {
    int32_t args[64];  // der Leser lässt höchstens 64 Argumente zu
    size_t n = o.args.size() < 64 ? o.args.size() : 64;
    for (size_t i = 0; i < n; ++i) args[i] = eval(o.args[i]);
    ++stats_.calls;
    ++stats_.calls_per_function[o.value];
    ++stats_.argc_per_function[o.value][n];
    const int32_t r = call(o.value, args, n);
    if (trace_) trace_(CallTrace{o.value, args, n, r, calling_script_});
    return r;
}

void ScriptVm::assign(const ScriptStmt& s) {
    const ScriptOperand& t = s.target;
    // Ziel bestimmen (Feldindex vor dem Wert, Lesereihenfolge).
    uint32_t word = 0;
    bool ok = true;
    if (t.kind == ScriptOperandKind::Var)
        ok = data_index(t.value, word);
    else if (t.kind == ScriptOperandKind::Index)
        ok = data_index(int64_t(t.value) + eval(t.args[0]), word);
    int32_t old = 0;
    if (ok) {
        if (t.kind == ScriptOperandKind::GameVar) {
            if (!vars_.get(t.value, t.a, t.b, room_, level_, old)) ++stats_.bad_game_var;
        } else {
            old = data_[word];
        }
    }
    int32_t v = s.assign >= ScriptAssignOp::Set ? eval(s.expr) : 0;
    int32_t nv = 0;
    switch (s.assign) {
        case ScriptAssignOp::Increment:
            nv = wrap(int64_t(old) + 1);
            break;
        case ScriptAssignOp::Decrement:
            nv = wrap(int64_t(old) - 1);
            break;
        case ScriptAssignOp::Set:
            nv = v;
            break;
        case ScriptAssignOp::Add:
            nv = wrap(int64_t(old) + v);
            break;
        case ScriptAssignOp::Subtract:
            nv = wrap(int64_t(old) - v);
            break;
        case ScriptAssignOp::Or:
            nv = old | v;
            break;
        case ScriptAssignOp::And:
            nv = old & v;
            break;
    }
    if (!ok) return;
    if (t.kind == ScriptOperandKind::GameVar) {
        if (!vars_.set(t.value, t.a, t.b, room_, level_, nv)) ++stats_.bad_game_var;
    } else {
        data_[word] = nv;
    }
}

bool ScriptVm::is_data_address(int32_t v) const {
    return v >= kDataBase && int64_t(v) < int64_t(kDataBase) + int64_t(data_.size()) * 4;
}

int32_t ScriptVm::data_var(uint32_t word) const {
    uint32_t w;
    return data_index(word, w) ? data_[w] : 0;
}

void ScriptVm::set_data_var(uint32_t word, int32_t v) {
    uint32_t w;
    if (data_index(word, w)) data_[w] = v;
}

int32_t ScriptVm::read_word(int32_t address, int32_t index) const {
    int64_t byte = int64_t(address) - kDataBase + int64_t(index) * 4;
    if (byte < 0 || byte + 4 > int64_t(data_.size()) * 4) {
        ++stats_.bad_data;
        return 0;
    }
    int32_t v;
    std::memcpy(&v, reinterpret_cast<const uint8_t*>(data_.data()) + byte, 4);
    return v;
}

void ScriptVm::write_word(int32_t address, int32_t index, int32_t v) {
    int64_t byte = int64_t(address) - kDataBase + int64_t(index) * 4;
    if (byte < 0 || byte + 4 > int64_t(data_.size()) * 4) {
        ++stats_.bad_data;
        return;
    }
    std::memcpy(reinterpret_cast<uint8_t*>(data_.data()) + byte, &v, 4);
}

std::string ScriptVm::read_string(int32_t address) const {
    if (!is_data_address(address)) return std::string();
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(data_.data());
    size_t start = size_t(address - kDataBase), end = data_.size() * 4, n = 0;
    while (start + n < end && bytes[start + n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(bytes + start), n);
}

std::string ScriptVm::describe(int32_t v) const {
    if (is_data_address(v)) {
        std::string s = read_string(v);
        bool text = !s.empty() && s.size() <= 64;
        for (unsigned char c : s) text = text && (c >= 0x20 && c != 0x7f);
        if (text) return "\"" + s + "\"";
        int32_t off = v - kDataBase;
        return "&" + std::to_string(off / 4) + (off % 4 ? "+" + std::to_string(off % 4) : std::string());
    }
    if (v >= kFuncRefBase && v < kFuncRefBase + 313) return "fn:" + std::to_string(v - kFuncRefBase);
    return std::to_string(v);
}

}  // namespace silver
