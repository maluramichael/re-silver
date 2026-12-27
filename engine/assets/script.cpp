#include "assets/script.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <stdexcept>

// Aufbau nach silver-reversing-sct docs/sct/*.md (nur gelesen), Abweichungen und eigene Befunde in
// docs/module-script.md. Der Leser ist eigenständig geschrieben.

namespace silver {
namespace {

constexpr uint32_t kBlock = 0xfffffffc;
constexpr uint32_t kExpr = 0xfffffffd;
constexpr uint32_t kNegate = 0x20000000;
constexpr uint32_t kSwitchTable = 64;  // feste Länge der Wert- und Sprungtabelle (belegt: Rest immer 0)
constexpr uint32_t kSwitchHeader = 4 + 2 * kSwitchTable;
constexpr int kMaxDepth = 256;
constexpr uint8_t kLinkCode = 0x40;
constexpr uint8_t kLinkData = 0xc0;

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error("SCT: " + what);
}

[[noreturn]] void fail_at(const std::string& what, uint32_t word) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), " (Codewort %u)", word);
    fail(what + buf);
}

std::string hex(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%x", v);
    return buf;
}

class CodeParser {
public:
    explicit CodeParser(ByteView code) : code_(code), words_(uint32_t(code.size / 4)) {}

    uint32_t words() const { return words_; }
    const std::set<uint32_t>& data_index_words() const { return data_index_words_; }

    uint32_t word(uint32_t i) const {
        if (i >= words_) fail_at("Code endet vorzeitig", i);
        return code_.read<uint32_t>(size_t(i) * 4);
    }

    // Block: 0xfffffffc, Länge in Wörtern einschließlich dieser zwei, dann Anweisungen bis genau zum Ende.
    uint32_t block(uint32_t p, std::vector<ScriptStmt>& out, int depth) {
        enter(depth, p);
        if (word(p) != kBlock) fail_at("Codeblock erwartet, gefunden " + hex(word(p)), p);
        uint32_t size = word(p + 1);
        if (size < 2 || size > words_ - p) fail_at("Blocklänge " + std::to_string(size) + " passt nicht", p);
        uint32_t end = p + size;
        uint32_t q = p + 2;
        while (q < end) {
            out.emplace_back();
            q = stmt(q, out.back(), depth + 1);
        }
        if (q != end) fail_at("Anweisung ragt über das Blockende", q);
        return end;
    }

private:
    void enter(int depth, uint32_t p) const {
        if (depth > kMaxDepth) fail_at("zu tief verschachtelt", p);
    }

    void note_data_index(uint32_t p) { data_index_words_.insert(p); }

    uint32_t expr(uint32_t p, ScriptExpr& e, int depth) {
        enter(depth, p);
        if (word(p) != kExpr) fail_at("Ausdruck erwartet, gefunden " + hex(word(p)), p);
        uint32_t n = word(p + 1);
        if (n == 0 || n > words_ - p) fail_at("Gliederzahl " + std::to_string(n) + " unplausibel", p);
        uint32_t q = p + 2;
        // Added one by one: an expression can claim as many items as the code has words, and they nest.
        for (uint32_t i = 0; i < n; ++i) {
            ScriptExprItem& it = e.items.emplace_back();
            uint32_t a = word(q);
            switch (a) {
                case 0:
                    it.kind = ScriptItemKind::Operand;
                    q = operand(q, it.operand, depth + 1);
                    break;
                case 2:
                    it.kind = ScriptItemKind::Int;
                    it.value = int32_t(word(q + 1));
                    q += 2;
                    break;
                case 3:
                case 4:
                    it.kind = ScriptItemKind(a);
                    it.value = int32_t(word(q + 1));
                    if (it.value < (a == 3 ? 1 : 0) || it.value > (a == 3 ? 7 : 5))
                        fail_at("unbekannter Operator " + std::to_string(a) + "/" + std::to_string(it.value), q);
                    q += 2;
                    break;
                case 6:
                    it.kind = ScriptItemKind::Logic;
                    it.value = int32_t(word(q + 1));
                    if (it.value > 1) fail_at("unbekannter logischer Operator " + std::to_string(it.value), q);
                    it.rhs.resize(1);
                    q = expr(q + 2, it.rhs[0], depth + 1);
                    break;
                default:
                    fail_at("unbekanntes Ausdrucksglied " + hex(a), q);
            }
        }
        return q;
    }

    // Erwartet word(p) == 0.
    uint32_t operand(uint32_t p, ScriptOperand& o, int depth) {
        enter(depth, p);
        uint32_t t = word(p + 1);
        o.negated = (t & kNegate) != 0;
        uint32_t k = t & ~kNegate;
        switch (k) {
            case 2:
            case 4:
                o.kind = ScriptOperandKind::GameVar;
                o.value = k;
                o.a = word(p + 2);
                o.b = word(p + 3);
                o.size = word(p + 4);
                if (o.size != 4) fail_at("Spielvariable mit Größe " + std::to_string(o.size), p);
                return p + 5;
            case 3: {
                o.kind = ScriptOperandKind::Call;
                o.value = word(p + 2);
                uint32_t argc = word(p + 3);
                if (argc > 64) fail_at("Argumentzahl " + std::to_string(argc) + " unplausibel", p);
                uint32_t q = p + 4;
                o.args.resize(argc);
                for (ScriptExpr& e : o.args) q = expr(q, e, depth + 1);
                return q;
            }
            case 5:
                o.kind = ScriptOperandKind::Index;
                o.value = word(p + 2);
                note_data_index(p + 2);
                o.args.resize(1);
                return expr(p + 3, o.args[0], depth + 1);
            case 6:
            case 7:
                o.kind = ScriptOperandKind(k);
                o.value = word(p + 2);
                note_data_index(p + 2);
                return p + 3;
            case 8:
                o.kind = ScriptOperandKind::FuncRef;
                o.value = word(p + 2);
                o.a = word(p + 3);
                return p + 4;
            default:
                fail_at("unbekannte Operandenart " + hex(t), p);
        }
    }

    uint32_t stmt(uint32_t p, ScriptStmt& s, int depth) {
        s.word = p;
        uint32_t a = word(p);
        if (a == kBlock) {
            s.kind = ScriptStmtKind::Block;
            return block(p, s.body, depth + 1);
        }
        if (a == 1) {
            uint32_t b = word(p + 1);
            switch (b) {
                case 0:
                    s.kind = ScriptStmtKind::If;
                    return block(expr(p + 2, s.expr, depth + 1), s.body, depth + 1);
                case 1:
                    s.kind = ScriptStmtKind::Else;
                    return block(p + 2, s.body, depth + 1);
                case 2:
                    s.kind = ScriptStmtKind::Return;
                    return p + 2;
                case 7:
                    s.kind = ScriptStmtKind::While;
                    return block(expr(p + 2, s.expr, depth + 1), s.body, depth + 1);
                case 8:
                    s.kind = ScriptStmtKind::Break;
                    return p + 2;
                case 9:
                    s.kind = ScriptStmtKind::Switch;
                    return switch_stmt(p, s, depth);
                default:
                    fail_at("unbekannte Steueranweisung 1/" + std::to_string(b), p);
            }
        }
        if (a != 0) fail_at("unbekannte Anweisung " + hex(a), p);

        if ((word(p + 1) & ~kNegate) == 1) {
            s.kind = ScriptStmtKind::RunScript;
            s.script = word(p + 2);
            return p + 3;
        }
        uint32_t q = operand(p, s.target, depth + 1);
        if (s.target.kind == ScriptOperandKind::Call) {
            s.kind = ScriptStmtKind::Call;
            return q;
        }
        if (s.target.kind != ScriptOperandKind::Var && s.target.kind != ScriptOperandKind::Index &&
            s.target.kind != ScriptOperandKind::GameVar)
            fail_at("Zuweisung an Operandenart " + std::to_string(uint32_t(s.target.kind)), p);
        if (word(q) != 7) fail_at("Zuweisung erwartet, gefunden " + hex(word(q)), q);
        uint32_t op = word(q + 1);
        if (op > 6) fail_at("unbekannte Zuweisung 7/" + std::to_string(op), q);
        s.kind = ScriptStmtKind::Assign;
        s.assign = ScriptAssignOp(op);
        q += 2;
        if (op >= uint32_t(ScriptAssignOp::Set)) q = expr(q, s.expr, depth + 1);
        return q;
    }

    // 1 9 Fallzahl Sonst, 64 Werte, 64 Sprünge (Byteversatz ab p), Ausdruck, Block. Sprünge zeigen auf eine
    // Anweisung direkt im Block (belegt, hier geprüft).
    uint32_t switch_stmt(uint32_t p, ScriptStmt& s, int depth) {
        uint32_t n = word(p + 2);
        uint32_t dflt = word(p + 3);
        if (n > kSwitchTable) fail_at("Switch mit " + std::to_string(n) + " Fällen", p);
        for (uint32_t i = n; i < kSwitchTable; ++i)
            if (word(p + 4 + i) != 0 || word(p + 4 + kSwitchTable + i) != 0)
                fail_at("Switch-Tabelle hinter dem letzten Fall nicht leer", p);
        uint32_t body_word = expr(p + kSwitchHeader, s.expr, depth + 1);
        uint32_t end = block(body_word, s.body, depth + 1);

        auto target = [&](uint32_t bytes) -> uint32_t {
            if (bytes % 4 != 0) fail_at("Switch-Sprung " + hex(bytes) + " nicht wortweise", p);
            uint32_t w = p + bytes / 4;
            if (w == end) return uint32_t(s.body.size());
            for (size_t i = 0; i < s.body.size(); ++i)
                if (s.body[i].word == w) return uint32_t(i);
            fail_at("Switch-Sprung " + hex(bytes) + " trifft keine Anweisung im Block", p);
        };
        s.cases.resize(n);
        for (uint32_t i = 0; i < n; ++i) {
            s.cases[i].value = int32_t(word(p + 4 + i));
            s.cases[i].stmt = target(word(p + 4 + kSwitchTable + i));
        }
        if (dflt != 0xffffffff) s.default_stmt = int32_t(target(dflt));
        return end;
    }

    ByteView code_;
    uint32_t words_;
    std::set<uint32_t> data_index_words_;  // Codewörter, die einen Datenindex tragen
};

}  // namespace

uint32_t script_checksum(ByteView file) {
    uint32_t sum = 0;
    for (size_t i = 4; i < file.size; ++i) sum += file.data[i];
    return sum;
}

int32_t ScriptFile::data_word(uint32_t word) const {
    if (word >= data_words()) fail("Datenwort " + std::to_string(word) + " außerhalb der Daten");
    return ByteView(data.data(), data.size()).read<int32_t>(size_t(word) * 4);
}

std::string ScriptFile::data_string(uint32_t word) const {
    if (word >= data_words()) fail("Datenwort " + std::to_string(word) + " außerhalb der Daten");
    size_t start = size_t(word) * 4;
    size_t n = 0;
    while (start + n < data.size() && data[start + n] != 0) ++n;
    if (start + n == data.size()) fail("Zeichenkette ab Datenwort " + std::to_string(word) + " ohne Nullbyte");
    return std::string(reinterpret_cast<const char*>(data.data() + start), n);
}

ScriptFile parse_script(ByteView file) {
    ScriptFile f;
    ScriptHeader& h = f.header;
    if (file.size < 36 || file.size % 4 != 0) fail("Dateigröße " + std::to_string(file.size) + " unplausibel");

    // Mit Prüfsumme liegt der Endversatz bei Offset 0x20 und trifft Größe - 4; ohne (swampy.sct) bei 0x1c.
    size_t base;
    if (file.read<uint32_t>(0x20) == file.size - 4) {
        base = 4;
        h.has_checksum = true;
        h.checksum = file.read<uint32_t>(0);
        if (h.checksum != script_checksum(file)) fail("Prüfsumme passt nicht");
    } else if (file.read<uint32_t>(0x1c) == file.size) {
        base = 0;
        h.has_checksum = false;
    } else {
        fail("Endversatz passt nicht zur Dateigröße");
    }
    ByteView body = file.from(base);
    ByteReader r(body);
    h.script_count = r.u32();
    h.code_offset = r.u32();
    h.table_offset = r.u32();
    h.data_size = r.u32();
    h.data_offset = r.u32();
    h.link_count = r.u32();
    h.link_offset = r.u32();
    h.end_offset = r.u32();

    // Abschnitte lückenlos: Kopf, Code, Tabelle, Daten, Verweise, Ende.
    if (h.code_offset != 0x20) fail("Codeversatz " + hex(h.code_offset) + " statt 0x20");
    if (h.table_offset < h.code_offset || h.table_offset > body.size || (h.table_offset - h.code_offset) % 4 != 0)
        fail("Tabellenversatz passt nicht");
    if (h.script_count == 0 || h.script_count > (body.size - h.table_offset) / 4) fail("Skriptzahl unplausibel");
    if (h.data_offset != h.table_offset + 4 * h.script_count) fail("Daten folgen nicht auf die Skripttabelle");
    if (h.data_size % 4 != 0 || h.data_size > body.size - h.data_offset) fail("Datengröße passt nicht");
    if (h.link_offset != h.data_offset + h.data_size) fail("Verweise folgen nicht auf die Daten");
    if (h.link_count > (body.size - h.link_offset) / 4 || h.end_offset != h.link_offset + 4 * h.link_count)
        fail("Verweistabelle trifft das Dateiende nicht");

    ByteView code = body.sub(h.code_offset, h.table_offset - h.code_offset);
    ByteView data = body.sub(h.data_offset, h.data_size);
    f.data.assign(data.begin(), data.end());

    // Skripte einzeln lesen. Gleiche Versätze kommen nicht vor, verschachtelte schon (black_in).
    CodeParser parser(code);
    f.scripts.resize(h.script_count);
    for (uint32_t i = 0; i < h.script_count; ++i) {
        Script& s = f.scripts[i];
        s.word = body.read<uint32_t>(h.table_offset + 4 * i);
        try {
            s.words = parser.block(s.word, s.body, 0) - s.word;
        } catch (const std::runtime_error& e) {
            fail("Skript " + std::to_string(i) + ": " + e.what());
        }
    }
    // Die nicht verschachtelten Skripte müssen den Code lückenlos füllen.
    std::vector<uint32_t> order(h.script_count);
    for (uint32_t i = 0; i < h.script_count; ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](uint32_t x, uint32_t y) { return f.scripts[x].word < f.scripts[y].word; });
    uint32_t pos = 0;
    int32_t outer = -1;
    for (uint32_t i : order) {
        Script& s = f.scripts[i];
        if (s.word < pos) {
            if (outer < 0 || s.word + s.words > f.scripts[outer].word + f.scripts[outer].words)
                fail("Skript " + std::to_string(i) + " überlappt ein anderes");
            s.parent = outer;
            continue;
        }
        if (s.word != pos) fail("Lücke im Code vor Skript " + std::to_string(i));
        pos = s.word + s.words;
        outer = int32_t(i);
    }
    if (pos != parser.words()) fail("Code hinter dem letzten Skript");

    // Verweistabelle: 0x40 muss genau die gefundenen Datenindizes im Code treffen, 0xc0 auf Datenwörter zeigen,
    // deren Wert selbst ein Datenindex ist.
    for (uint32_t i = 0; i < h.link_count; ++i) {
        uint32_t link = body.read<uint32_t>(h.link_offset + 4 * i);
        uint8_t type = uint8_t(link >> 24);
        uint32_t w = link & 0xffffff;
        if (type == kLinkCode) {
            f.code_links.push_back(w);
        } else if (type == kLinkData) {
            if (w >= f.data_words()) fail("Datenverweis " + hex(link) + " außerhalb der Daten");
            if (uint32_t(f.data_word(w)) >= f.data_words()) fail("Datenverweis " + hex(link) + " zeigt hinaus");
            f.data_links.push_back(w);
        } else {
            fail("unbekannte Verweisart " + hex(link));
        }
    }
    std::sort(f.code_links.begin(), f.code_links.end());
    std::sort(f.data_links.begin(), f.data_links.end());
    const std::set<uint32_t>& found = parser.data_index_words();
    if (!std::equal(f.code_links.begin(), f.code_links.end(), found.begin(), found.end()))
        fail("Codeverweise (" + std::to_string(f.code_links.size()) + ") passen nicht zu den Datenindizes im Code (" +
             std::to_string(found.size()) + ")");
    for (uint32_t w : found)
        if (parser.word(w) >= f.data_words()) fail_at("Datenindex außerhalb der Daten", w);
    return f;
}

}  // namespace silver
