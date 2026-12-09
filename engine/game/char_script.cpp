#include "game/char_script.h"

#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/animation_set.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "script/vm.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;

// Anzahl der Operanden je Opcode, 0 bis 38 (Tabelle der Exe bei 0x6b8a00).
const int kArgc[39] = {3, 1, 3, 2, 1, 1, 2, 0, 0, 1, 3, 2, 1, 3, 0, 0, 2, 3, 1, 0,
                       0, 1, 1, 0, 1, 1, 2, 0, 3, 1, 1, 3, 2, 4, 2, 0, 0, 1, 1};

// Zustände des Interpreters (Nummern der Exe, 0x467ea0).
enum State {
    kInit = 0,
    kStart = 1,
    kPoll = 2,
    // Gespräch (Opcode 9): der Angesprochene geht hin (4, 6) und wartet (3), der andere dreht sich (5, 9); dann macht
    // einer eine Geste (7, 10, 11), der andere antwortet (8, 12, 13, 14), 15 entscheidet über die nächste Runde.
    kAnswer = 3,
    kInvited = 4,
    kWaiting = 5,
    kComing = 6,
    kSpeak = 7,
    kListen = 8,
    kTurning = 9,
    kSpeakWait = 10,
    kSpeakAnim = 11,
    kListenWait = 12,
    kListenAnim = 13,
    kListened = 14,
    kSpoke = 15,
};

// Gesten der Gespräche (Zeichenketten der Exe bei 0x6b89a8 und 0x6b8958).
const char* const kSpeakGestures[10] = {"gstqustn", "bravado", "fistshak", "angry",   "talk15",
                                        "talk15b",  "talk15c", "talk15d",  "talk15e", "ahem"};
const char* const kReplyGestures[10] = {"no",       "yes",     "confused", "madlaugh", "emph_no",
                                        "head_nod", "bigsigh", "what",     "calmdown", "head_sad"};

float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / kPi;
}

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

}  // namespace

int CharScripts::argc_of(int op) {
    return op >= 0 && op <= 38 ? kArgc[op] : -1;
}

int CharScripts::read(const Entry& r, int idx) const {
    return s_.vm_->read_word(r.base, idx);
}

void CharScripts::start(int32_t actor, int32_t list_address, bool restart) {
    if (!s_.vm_->is_data_address(list_address)) {
        log_line("Befehlsliste für %d: Adresse %d liegt nicht im Datenbereich", int(actor), int(list_address));
        return;
    }
    const auto it = runs_.find(actor);
    if (it != runs_.end() && !restart) {
        it->second.head = list_address;
        return;
    }
    Entry r;
    r.actor = actor;
    r.head = r.base = list_address;
    runs_[actor] = r;
}

std::vector<CharScripts::Entry> CharScripts::snapshot() const {
    std::vector<Entry> out;
    out.reserve(runs_.size());
    for (const auto& kv : runs_) out.push_back(kv.second);
    return out;
}

void CharScripts::restore(const std::vector<Entry>& e) {
    runs_.clear();
    for (const Entry& x : e) runs_[x.actor] = x;
}

int32_t CharScripts::pc_of(int32_t actor) const {
    const auto it = runs_.find(actor);
    if (it == runs_.end()) return -1;
    int n = 0;
    for (int w = 0; w < it->second.pc && n < 100000;) {
        const int a = argc_of(read(it->second, w));
        if (a < 0) break;
        w += a + 1, ++n;
    }
    return n;
}

bool CharScripts::halted(int32_t actor) const {
    const auto it = runs_.find(actor);
    return it != runs_.end() && it->second.state != kInit && read(it->second, it->second.pc) == 8;
}

void CharScripts::tick() {
    for (auto it = runs_.begin(); it != runs_.end();) {
        Actor* a = s_.find(it->first);
        if (!a || a->gone) {
            it = runs_.erase(it);
            continue;
        }
        Entry& r = it->second;
        ++it;
        // Die Liste ruht bei toten und kämpfenden Figuren (in der Exe läuft Modul 13 als letztes und gibt den
        // Vortritt), bei abgeschaltetem Modul und während der Spieler mit der Figur spricht (Zustände 16 bis 19).
        const Fighter* f = s_.combat() ? s_.combat()->fighter(r.actor) : nullptr;
        if (r.bad || a->dead || a->engaged || (f && f->list_off)) continue;
        if (s_.dialog().active() && s_.dialog().partner() == r.actor) continue;
        switch (r.state) {
            case kInit:
                r.base = r.head, r.pc = 0, r.index = -1, r.partner = 0;
                r.state = kStart;
                break;
            case kStart:
                if (start_op(r, *a) && r.state == kStart) r.state = kPoll;
                break;
            case kPoll:
                if (poll_op(r, *a)) r.state = kStart;
                break;
            default:
                talk(r, *a);
                break;
        }
    }
}

void CharScripts::advance(Entry& r) const {
    r.pc += std::max(0, argc_of(read(r, r.pc))) + 1;
}

bool CharScripts::idle(const Actor& a) const {
    const Fighter* f = s_.combat() ? s_.combat()->fighter(a.handle) : nullptr;
    return !a.moving() && !a.one_shot && (!f || f->phase == Phase::Idle);
}

bool CharScripts::play(Actor& a, const std::string& name) {
    const AnimInfo* info = s_.chars_.anim(a.set ? a.set->folder : std::string(), name);
    if (!info) {
        log_line("Befehlsliste %d: Animation %s für %s fehlt", int(a.handle), name.c_str(), a.id.c_str());
        return false;
    }
    a.path.clear();
    a.path_index = 0;
    s_.set_anim(a, info->path, info->frames, true);
    a.state = ActorState::Action;
    return true;
}

bool CharScripts::walk(Entry& r, Actor& a, const Vec3& p, bool straight) {
    if (!s_.walk_to(a, p, straight)) return false;  // die Anweisung beginnt im nächsten Takt neu
    r.goal = a.path.empty() ? a.position : a.path.back();
    return true;
}

int CharScripts::roll(const Entry& r, int lo, int hi) const {
    const uint32_t h =
        uint32_t(s_.tick_) * 2654435761u + uint32_t(r.actor) * 40503u + uint32_t(r.pc) * 977u + s_.seed_salt();
    return hi > lo ? lo + int((h >> 8) % uint32_t(hi - lo)) : lo;
}

int32_t CharScripts::call(uint32_t function, std::initializer_list<int32_t> args) {
    return call_game_function(*s_.api_, function, args.begin(), args.size());
}

bool CharScripts::start_op(Entry& r, Actor& a) {
    const int op = read(r, r.pc);
    if (argc_of(op) < 0) {  // die Exe lehnt die Liste beim Setzen ab (0x468410)
        log_line("Befehlsliste %d: unbekannter Opcode %d bei Wort %d, Figur bleibt stehen", int(r.actor), op, r.pc);
        r.bad = true;
        return false;
    }
    auto arg = [&](int i) { return read(r, r.pc + 1 + i); };
    // Operand &Wort: Wert der Variablen an dieser Adresse (Figur oder Gegenstand), 0 ohne Datenadresse.
    auto var = [&](int i) { return s_.vm_->is_data_address(arg(i)) ? s_.vm_->read_word(arg(i), 0) : 0; };
    auto point = [&](int i) { return Vec3{float(arg(i)), float(arg(i + 1)), float(arg(i + 2))}; };
    auto skip = [&] {  // nicht ausführbar: weiter (eigene Wahl, die Exe bliebe hängen)
        advance(r);
        return false;
    };
    const Fighter* f = s_.combat() ? s_.combat()->fighter(r.actor) : nullptr;

    switch (op) {
        // Ohne Weg bleibt die Anweisung stehen, die Exe versucht es weiter (0x467a40).
        case 0:
            return walk(r, a, point(0), false);
        case 10:
            return walk(r, a, point(0), true);
        case 29: {
            const Actor* t = s_.find(var(0));
            return t ? walk(r, a, t->position, false) : skip();
        }
        case 13:
        case 17:
        case 31: {  // Punkt aus dem Feld
            const int n = std::max(1, arg(0));
            r.index = arg(2) == 0 ? roll(r, 0, n) : (r.index + 1) % n;
            if (!s_.vm_->is_data_address(arg(1))) return skip();
            const int32_t at = arg(1) + r.index * 12;
            if (op == 31) {
                call(29, {r.actor, at});
                return true;
            }
            const Vec3 p{float(s_.vm_->read_word(at, 0)), float(s_.vm_->read_word(at, 1)),
                         float(s_.vm_->read_word(at, 2))};
            return walk(r, a, p, op == 13);
        }
        case 1: {
            if (const Actor* t = s_.find(var(0))) a.yaw = yaw_to(a.position, t->position, a.yaw);
            return true;
        }
        case 2:
            a.yaw = yaw_to(a.position, point(0), a.yaw);
            return true;
        case 3:
            return play(a, s_.vm_->read_string(arg(0))) || skip();
        case 5:
            r.count = arg(0);
            return true;
        case 11:
            r.count = roll(r, arg(0), arg(1) + 1);
            return true;
        case 28:
            if (!idle(a)) return false;
            r.count = std::max(1, arg(1));
            return play(a, s_.vm_->read_string(arg(0))) || skip();
        case 9: {
            r.rounds = roll(r, 3, 9);
            const auto it = runs_.find(var(0));
            const Actor* t = s_.find(var(0));
            if (t && !t->dead && it != runs_.end() && it->first != r.actor) {
                it->second.state = kInvited;
                it->second.partner = r.actor;
                r.partner = it->first;
                r.state = kWaiting;
                advance(r);
            }
            return true;
        }
        case 12:
            call(226, {r.actor, arg(0), 10000});
            return true;
        case 14:
            a.running = false;
            return true;
        case 15:
            a.running = true;
            return true;
        case 16:
            if (s_.vm_->is_data_address(arg(0))) s_.vm_->write_word(arg(0), 0, arg(1));
            return true;
        case 18:
            call(30, {r.actor, var(0)});
            return true;
        case 19:
        case 20: {
            const int32_t marks = s_.vars_.object_field(r.actor, GameVars::kObject, GameVars::kObjectMarks);
            s_.vars_.set_object_field(r.actor, GameVars::kObject, GameVars::kObjectMarks,
                                      op == 19 ? marks | GameVars::kObjectHidden : marks & ~GameVars::kObjectHidden);
            return true;
        }
        case 21:
            call(229, {r.actor, var(0)});
            return true;
        case 22:
            call(253, {r.actor, var(0)});
            return true;
        case 23:
        case 36:
            if (!f || !f->target) return false;  // wartet auf ein Ziel
            call(op == 23 ? 30 : 28, {r.actor, f->target});
            return true;
        case 24:
            call(80, {r.actor, arg(0)});
            return true;
        case 25:
            call(71, {r.actor, arg(0)});
            return true;
        case 26:
            call(260, {r.actor, arg(0), arg(1)});
            return true;
        case 27:
            call(41, {r.actor});
            return true;
        case 30:
            call(81, {r.actor, arg(0)});
            return true;
        case 32:
            call(75, {arg(0), arg(1)});
            return true;
        case 33:
            call(236, {arg(0), arg(1), arg(2), arg(3)});
            return true;
        case 34:
            call(149, {r.actor, arg(0), arg(1)});
            return true;
        case 35:
            if (!a.hero) a.gone = true;
            return true;
        case 37:
            call(202, {r.actor, var(0), 0});
            return true;
        case 38:
            call(20, {r.actor, arg(0)});
            return true;
        default:
            return true;  // 4, 6, 7, 8: nur die Abfrage
    }
}

bool CharScripts::poll_op(Entry& r, Actor& a) {
    auto arg = [&](int i) { return read(r, r.pc + 1 + i); };
    switch (read(r, r.pc)) {
        case 0:
        case 17:
        case 29:
            // Angekommen: weiter. Steht die Figur woanders (Kampf, Teleport), beginnt der Weg neu (0x467a40).
            if (a.moving()) return false;
            if (dist_xz(a.position, r.goal) <= 40.0f) advance(r);
            return true;
        case 10:
        case 13:
            if (a.moving()) return false;
            break;
        case 1:
        case 2:
        case 12:
        case 18:
        case 23:
        case 27:
        case 31:
        case 36:
            if (!idle(a)) return false;
            break;
        case 3:
            if (a.one_shot) return false;
            break;
        case 4:
            if (!s_.vm_->is_data_address(arg(0)) || s_.vm_->read_word(arg(0), 0) == 0) return false;
            break;
        case 5:
        case 11:
            if (--r.count > 0) return false;
            break;
        case 6: {  // Sprung zur Anweisung Nummer arg(0)
            int w = 0;
            for (int n = 0; n < arg(0) && n < 100000; ++n) {
                const int ar = argc_of(read(r, w));
                if (ar < 0) break;
                w += ar + 1;
            }
            r.pc = w;
            return true;
        }
        case 7:
            r.base = r.head, r.pc = 0;
            return true;
        case 8:
            return false;
        case 28:
            if (a.one_shot) return false;
            if (--r.count > 0 && play(a, s_.vm_->read_string(arg(0)))) return false;
            break;
        default:
            break;
    }
    advance(r);
    return true;
}

void CharScripts::talk(Entry& r, Actor& a) {
    const auto it = runs_.find(r.partner);
    Actor* t = s_.find(r.partner);
    if (it == runs_.end() || !t || t->dead || t->gone) {
        r.state = kStart, r.partner = 0;
        return;
    }
    Entry& other = it->second;
    auto gesture = [&](const char* const* names, State next) {
        if (--r.count > 0) return;
        play(a, names[roll(r, 0, 10)]);
        r.state = next;
    };
    switch (r.state) {
        case kInvited: {  // der Angesprochene geht hin (Abstand vermutet, die Exe rechnet mit den Figurenradien)
            const float d = dist_xz(a.position, t->position);
            if (d > 200.0f) walk(r, a, a.position + (t->position - a.position) * ((d - 150.0f) / d), false);
            r.state = kComing;
            break;
        }
        case kComing:
            if (!a.moving()) r.state = kAnswer;
            break;
        case kWaiting:
            if (other.state != kAnswer) break;
            a.yaw = yaw_to(a.position, t->position, a.yaw);
            t->yaw = yaw_to(t->position, a.position, t->yaw);
            r.state = kTurning;
            break;
        case kTurning:
            if (idle(a)) r.state = kSpeak;
            break;
        case kAnswer:
            if (idle(a) && other.state == kSpeak) r.state = kListen;
            break;
        case kSpeak:
            r.count = roll(r, 50, 101);
            r.state = kSpeakWait;
            break;
        case kSpeakWait:
            gesture(kSpeakGestures, kSpeakAnim);
            break;
        case kSpeakAnim:
            if (!a.one_shot) r.state = kSpoke;
            break;
        case kListen:
            if (other.state != kSpeakAnim) break;
            r.count = roll(r, 40, 81);
            r.state = kListenWait;
            break;
        case kListenWait:
            gesture(kReplyGestures, kListenAnim);
            break;
        case kListenAnim:
            if (!a.one_shot) r.state = kListened;
            break;
        case kSpoke:
            if (--r.rounds >= 1) {  // beide machen mit ihrer Liste weiter
                r.state = kStart;
                other.state = kStart;
            } else if (other.state == kListened) {
                const bool swap = roll(r, 0, 101) >= 51;
                r.state = swap ? kSpeak : kListen;
                other.state = swap ? kListen : kSpeak;
            }
            break;
        default:
            break;  // kListened: der Sprecher entscheidet
    }
}

}  // namespace silver::game
