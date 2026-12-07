#include "audio/sound_table.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

#include "assets/game_data.h"
#include "assets/script.h"
#include "core/file.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string with_wav(std::string name) {
    name = lower(name);
    if (name.size() < 4 || name.compare(name.size() - 4, 4, ".wav") != 0) name += ".wav";
    return name;
}

struct Reader {
    const ScriptFile& f;
    std::set<uint32_t> pointers;  // Datenwörter mit Datenindex (Verweise 0xc0)

    explicit Reader(const ScriptFile& file) : f(file), pointers(file.data_links.begin(), file.data_links.end()) {}

    int32_t word(uint32_t w) const {
        if (w >= f.data_words()) throw std::runtime_error("sfxdefs: Datenwort " + std::to_string(w) + " außerhalb");
        return f.data_word(w);
    }
    bool is_pointer(uint32_t w) const { return pointers.count(w) != 0; }
    // Zeiger an Datenwort w. Prüft, dass die Verweistabelle das Wort als Zeiger führt. Belegt: Zeiger auf Datenwort
    // 0 kommen vor (Satz 0 zeigt einmal auf den Eintrag "BLANK" an Wort 0), deshalb ist eine 0 nur dann
    // Listenende, wenn die Verweistabelle das Wort nicht als Zeiger führt.
    uint32_t pointer(uint32_t w) const {
        const int32_t v = word(w);
        if (!is_pointer(w))
            throw std::runtime_error("sfxdefs: Wort " + std::to_string(w) + " (Wert " + std::to_string(v) +
                                     ") ist kein Zeiger");
        if (v < 0 || uint32_t(v) >= f.data_words()) throw std::runtime_error("sfxdefs: Zeiger außerhalb");
        return uint32_t(v);
    }
    bool list_end(uint32_t w) const { return word(w) == 0 && !is_pointer(w); }
    // Liste von Zeigern bis zu einer 0, die kein Zeiger ist.
    std::vector<uint32_t> list(uint32_t w) const {
        std::vector<uint32_t> out;
        for (; !list_end(w); ++w) out.push_back(pointer(w));
        return out;
    }
    SoundVariant variant(uint32_t w) const {
        SoundVariant v;
        v.frame = word(w);
        v.name = f.data_string(pointer(w + 1));
        v.field2 = word(w + 2);
        v.volume = word(w + 3);
        v.mode = word(w + 4);
        v.field5 = word(w + 5);
        return v;
    }
    SoundEntry entry(uint32_t w) const {
        SoundEntry e;
        size_t limit = 0;  // Zufallskopf: genau so viele Gruppen
        if (word(w) == -3) {
            e.random = true;
            limit = size_t(word(w + 1));
            w += 6;
        }
        for (int32_t v = word(w); v != -1; v = word(w)) {
            if (v == -7) {
                // Belegt: -7 und ein negatives Wort -n beenden den Eintrag statt -1, n ist dabei immer die Zahl
                // der Gruppen davor. Vermutet: die Gruppen wiederholen sich, solange die Animation läuft.
                const int32_t n = word(w + 1);
                if (n >= 0) throw std::runtime_error("sfxdefs: -7 ohne negative Zahl");
                e.repeat = -n;
                break;
            }
            e.variants.push_back(variant(w));
            w += 6;
            if (e.variants.size() > 256) throw std::runtime_error("sfxdefs: Eintrag ohne Ende");
        }
        if (e.variants.empty()) throw std::runtime_error("sfxdefs: leerer Eintrag");
        if (e.random && e.variants.size() != limit) throw std::runtime_error("sfxdefs: Zufallszahl passt nicht");
        return e;
    }
};

// Zuweisungen an Spielvariablen in Skript 0, in Dateireihenfolge.
struct GameVarAssign {
    uint32_t var = 0;
    bool is_address = false;
    int32_t value = 0;  // Adresse (Datenwort) oder Zahl
};

void collect(const std::vector<ScriptStmt>& body, std::vector<GameVarAssign>& out) {
    for (const ScriptStmt& s : body) {
        if (s.kind == ScriptStmtKind::Assign && s.assign == ScriptAssignOp::Set &&
            s.target.kind == ScriptOperandKind::GameVar && s.expr.items.size() == 1) {
            const ScriptExprItem& it = s.expr.items[0];
            if (it.kind == ScriptItemKind::Int) {
                out.push_back({s.target.b, false, it.value});
            } else if (it.kind == ScriptItemKind::Operand && it.operand.kind == ScriptOperandKind::AddrOf) {
                out.push_back({s.target.b, true, int32_t(it.operand.value)});
            }
        }
        collect(s.body, out);
    }
}

}  // namespace

const SoundEntry* SoundTable::entry(int32_t set, int32_t number) const {
    if (set < 0 || size_t(set) >= sets.size()) return nullptr;
    const SoundSet& s = sets[size_t(set)];
    if (number < 1 || size_t(number) > s.entries.size()) return nullptr;
    return &s.entries[size_t(number) - 1];
}

SoundTable parse_sound_table(const ScriptFile& sfxdefs) {
    if (sfxdefs.scripts.empty()) throw std::runtime_error("sfxdefs: kein Skript");
    std::vector<GameVarAssign> assigns;
    collect(sfxdefs.scripts[0].body, assigns);
    // Belegt: Skript 0 setzt genau drei Spielvariablen, erst die Satzliste (Adresse), dann eine Zahl, dann die
    // zweite Liste (Adresse).
    if (assigns.size() != 3 || !assigns[0].is_address || assigns[1].is_address || !assigns[2].is_address)
        throw std::runtime_error("sfxdefs: Skript 0 setzt nicht Satzliste, Zahl und zweite Liste");

    const Reader r(sfxdefs);
    SoundTable t;
    t.set_list_var = assigns[0].var;
    t.general_events_var = assigns[1].var;
    t.override_list_var = assigns[2].var;
    t.general_events = assigns[1].value;

    // Belegt: die Satzliste hat 85 Einträge, Satz 10 und 13 sind leer.
    for (uint32_t set : r.list(uint32_t(assigns[0].value))) {
        SoundSet s;
        for (uint32_t e : r.list(set)) s.entries.push_back(r.entry(e));
        t.sets.push_back(std::move(s));
    }
    for (uint32_t list : r.list(uint32_t(assigns[2].value))) {
        // Paare (Ereignis, Zeiger auf Eintrag), solange ein Zeiger folgt; dann eine 0.
        std::vector<SoundOverride> o;
        uint32_t p = list;
        for (; r.is_pointer(p + 1); p += 2) o.push_back({r.word(p), r.entry(r.pointer(p + 1))});
        if (r.word(p) != 0) throw std::runtime_error("sfxdefs: Ersetzungsliste ohne Ende");
        t.overrides.push_back(std::move(o));
    }
    return t;
}

SoundTable load_sound_table(const GameData& data) {
    const std::vector<uint8_t> bytes = read_file(data.path("sound/sfxdefs.sct"));
    return parse_sound_table(parse_script({bytes.data(), bytes.size()}));
}

std::string sound_file(const std::string& name) {
    return "sound/" + with_wav(name);
}

std::string music_file(const std::string& bgm_name) {
    return "sound/" + with_wav(bgm_name);
}

std::string music_loop_file(const std::string& bgm_name) {
    std::string f = music_file(bgm_name);  // sound/<name>.wav
    const size_t digit = f.size() - 5;
    if (f.size() < 11 || f[digit] != '1') return std::string();
    f[digit] = '2';
    return f;
}

std::string speech_file(const std::string& room, const std::string& reply) {
    size_t skip = 0;
    while (skip < reply.size() && (reply[skip] == '?' || reply[skip] == '+' || reply[skip] == '$')) ++skip;
    return "levels/" + lower(room) + "/" + with_wav(reply.substr(skip));
}

}  // namespace silver
