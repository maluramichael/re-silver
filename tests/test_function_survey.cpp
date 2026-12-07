// Erhebung über die Skriptfunktionen aller 461 Dateien (Meilenstein 8): Argumentarten je Funktion, Raum- und
// Gebietsnamen als Argumente, Raumwechsel aus Skripten (Funktion 230), PAK-Varianten (Funktion 280 und Raumfeld +4),
// Filme (203), Zielzustände von 230 und 278, is_room_cleared über 279, Weltkarte (levels/map.sct) und Erreichbarkeit
// aller Gebiete über Ausgänge, Skript-Raumwechsel (230, 193) und Ausgänge der PAK-Varianten rep<n>.pak.
// Nur Zählungen und Ausgabe, keine Spiellogik. Deutung und Belege: docs/module-funktionen.md, Tabelle
// docs/funktionen.tsv. Mit SILVER_SURVEY=1 schreibt der Test zusätzlich je Funktion die Argumentarten und alle
// Raumwechsel aus.
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "assets/game_data.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "script/functions.h"
#include "world/exits.h"
#include "world/navigation.h"
#include "world/room_walk.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}
std::string num(size_t n) {
    return std::to_string(n);
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Argument eines Aufrufs, grob nach Art.
struct Arg {
    enum Kind { Int, Str, Addr, Var, GameVar, Call, Expr } kind = Expr;
    int32_t value = 0;  // Int: Zahl; Call: Funktion; GameVar: b
    uint32_t word = 0;  // Str, Addr: Datenwort
    std::string text;   // Str: Zeichenkette
};

struct CallRec {
    std::string file;  // relativ zu silver/, z. B. levels/gno/boilarea/boilarea.sct
    std::string room;  // "gebiet/raum" bei Raumskripten, sonst leer
    uint32_t fn = 0;
    bool value = false;  // Rückgabe genutzt (Aufruf in einem Ausdruck)
    std::vector<Arg> args;
    const ScriptFile* sf = nullptr;
};

// Zeichenkette ab Datenwort, nur wenn nullterminiert und druckbar (mindestens 1 Zeichen).
bool data_text(const ScriptFile& f, uint32_t word, std::string& out) {
    size_t start = size_t(word) * 4, n = 0;
    if (start >= f.data.size()) return false;
    while (start + n < f.data.size() && f.data[start + n] != 0) {
        unsigned char c = f.data[start + n];
        if (c < 0x20 || c > 0x7e) return false;
        ++n;
    }
    if (n == 0 || start + n == f.data.size()) return false;
    out.assign(reinterpret_cast<const char*>(f.data.data() + start), n);
    return true;
}

Arg classify(const ScriptFile& f, const ScriptExpr& e) {
    Arg a;
    if (e.items.size() == 1) {
        const ScriptExprItem& it = e.items[0];
        if (it.kind == ScriptItemKind::Int) {
            a.kind = Arg::Int;
            a.value = it.value;
        } else if (it.kind == ScriptItemKind::Operand) {
            const ScriptOperand& o = it.operand;
            if (o.kind == ScriptOperandKind::AddrOf) {
                a.word = o.value;
                a.kind = data_text(f, o.value, a.text) ? Arg::Str : Arg::Addr;
            } else if (o.kind == ScriptOperandKind::Var || o.kind == ScriptOperandKind::Index) {
                a.kind = Arg::Var;
                a.word = o.value;
            } else if (o.kind == ScriptOperandKind::GameVar) {
                a.kind = Arg::GameVar;
                a.value = int32_t(o.value == 2 ? o.b : 1000 + o.a * 100 + o.b);
            } else if (o.kind == ScriptOperandKind::Call) {
                a.kind = Arg::Call;
                a.value = int32_t(o.value);
            }
        }
    }
    return a;
}

struct Survey {
    std::vector<CallRec> calls;
    // Zuweisungen an Raumfelder des laufenden Raums (Zeiger 9): Versatz -> (Raum, Wert, -1 wenn kein fester Wert)
    std::vector<std::tuple<std::string, uint32_t, int32_t>> scene_writes;
    // Je Raum die Werte, mit denen das Skript ein Raumfeld vergleicht (switch-Fälle und "== n"):
    // Versatz 8 (room_state) und 44 (is_room_cleared).
    std::map<std::string, std::set<int32_t>> state_values, cleared_values;
    const ScriptFile* cur = nullptr;
    std::string file, room;

    static bool scene_var(const ScriptExprItem& it, uint32_t offset) {
        return it.kind == ScriptItemKind::Operand && it.operand.kind == ScriptOperandKind::GameVar &&
               it.operand.value == 4 && it.operand.a == 9 && it.operand.b == offset && !it.operand.negated;
    }
    void expr(const ScriptExpr& e) {
        for (size_t i = 0; i < e.items.size(); ++i) {
            const ScriptExprItem& it = e.items[i];
            if (i + 2 < e.items.size() && e.items[i + 1].kind == ScriptItemKind::Compare && e.items[i + 1].value == 2 &&
                e.items[i + 2].kind == ScriptItemKind::Int && !room.empty()) {
                if (scene_var(it, 8)) state_values[room].insert(e.items[i + 2].value);
                if (scene_var(it, 44)) cleared_values[room].insert(e.items[i + 2].value);
            }
            if (it.kind == ScriptItemKind::Operand) operand(it.operand, true);
            for (const ScriptExpr& r : it.rhs) expr(r);
        }
    }
    void operand(const ScriptOperand& o, bool value) {
        if (o.kind == ScriptOperandKind::Call) {
            CallRec c;
            c.file = file;
            c.room = room;
            c.fn = o.value;
            c.value = value;
            c.sf = cur;
            for (const ScriptExpr& a : o.args) c.args.push_back(classify(*cur, a));
            calls.push_back(std::move(c));
        }
        for (const ScriptExpr& a : o.args) expr(a);
    }
    void stmts(const std::vector<ScriptStmt>& body) {
        for (const ScriptStmt& s : body) {
            if (s.kind == ScriptStmtKind::Call) operand(s.target, false);
            if (s.kind == ScriptStmtKind::Assign) {
                operand(s.target, true);
                const ScriptOperand& t = s.target;
                if (t.kind == ScriptOperandKind::GameVar && t.value == 4 && t.a == 9) {
                    int32_t v = -1;
                    if (s.assign == ScriptAssignOp::Set && s.expr.items.size() == 1 &&
                        s.expr.items[0].kind == ScriptItemKind::Int)
                        v = s.expr.items[0].value;
                    scene_writes.emplace_back(room, t.b, v);
                }
            }
            if (s.kind == ScriptStmtKind::Switch && s.expr.items.size() == 1 && scene_var(s.expr.items[0], 8) &&
                !room.empty())
                for (const ScriptCase& c : s.cases) state_values[room].insert(c.value);
            if (!s.expr.items.empty()) expr(s.expr);
            stmts(s.body);
        }
    }
};

// Raumordner zu einem Namenspaar aus einem Skript (Groß/klein egal).
std::string room_key(const std::string& zone, const std::string& room) {
    return lower(zone) + "/" + lower(room);
}

// Gleiche Datei trotz verschiedener Schreibweise (Schrägstriche, Groß/klein).
bool same_file(std::string a, std::string b) {
    for (std::string* s : {&a, &b})
        for (char& c : *s) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    return a == b;
}

std::string describe(const Arg& a) {
    switch (a.kind) {
        case Arg::Int:
            return "int";
        case Arg::Str:
            return "str";
        case Arg::Addr:
            return "adr";
        case Arg::Var:
            return "var";
        case Arg::GameVar:
            return "gv";
        case Arg::Call:
            return "call";
        default:
            return "expr";
    }
}

}  // namespace

SILVER_TEST_DATA(function_survey) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);

    // Alle Skripte lesen (verschachtelte Blöcke nur einmal, wie tests/test_vm.cpp).
    std::vector<std::pair<std::string, ScriptFile>> files;
    for (const std::string& path : data.find("sct")) {
        std::vector<uint8_t> bytes = read_file(path);
        std::string rel = lower(path);
        for (char& c : rel)
            if (c == '\\') c = '/';
        size_t p = rel.rfind("/silver/");
        rel = p == std::string::npos ? rel : rel.substr(p + 8);
        files.emplace_back(rel, parse_script(view(bytes)));
    }
    Survey s;
    for (auto& [rel, f] : files) {
        s.cur = &f;
        s.file = rel;
        s.room.clear();
        // levels/<gebiet>/<raum>/<raum>.sct
        if (rel.compare(0, 7, "levels/") == 0) {
            size_t a = rel.find('/', 7), b = a == std::string::npos ? a : rel.find('/', a + 1);
            if (b != std::string::npos) s.room = rel.substr(7, b - 7);
        }
        for (const Script& sc : f.scripts)
            if (sc.parent < 0) s.stmts(sc.body);
    }
    check(files.size() == 461 && s.calls.size() == 20733,
          "Erhebung: " + num(files.size()) + " Dateien, " + num(s.calls.size()) + " Aufrufe (erwartet 461, 20.733)");

    std::set<std::string> rooms;
    for (const std::string& r : list_rooms(data)) rooms.insert(r);
    std::set<std::string> intro;
    for (const char* ext : {"smk", "avi"})
        for (const std::string& p : data.find(ext)) {
            std::string l = lower(p);
            for (char& c : l)
                if (c == '\\') c = '/';
            if (l.find("/silver/intro/") == std::string::npos) continue;
            size_t a = l.find_last_of('/'), b = l.find_last_of('.');
            intro.insert(l.substr(a + 1, b - a - 1));
        }

    // 1. Funktionen mit Gebiet und Raum als Zeichenketten: Stelle des Gebiets je Funktion.
    const std::map<uint32_t, int> zone_arg = {{77, 2},  {113, 0}, {124, 2}, {130, 0}, {192, 1},
                                              {193, 1}, {230, 0}, {278, 0}, {279, 0}, {280, 0}};
    size_t named = 0, named_ok = 0;
    for (const CallRec& c : s.calls) {
        auto it = zone_arg.find(c.fn);
        if (it == zone_arg.end()) continue;
        const Arg& z = c.args[it->second];
        const Arg& r = c.args[it->second + 1];
        if (z.kind != Arg::Str || r.kind != Arg::Str) continue;
        ++named;
        if (rooms.count(room_key(z.text, r.text)))
            ++named_ok;
        else
            std::printf("     %s: Funktion %u nennt %s/%s (kein Raumordner)\n", c.file.c_str(), c.fn, z.text.c_str(),
                        r.text.c_str());
    }
    check(named > 200 && named == named_ok, "Raumnamen: alle " + num(named) +
                                                " Gebiet/Raum-Paare in 77, 113, 124, 130, 192, 193, 230, 278, 279, "
                                                "280 sind Raumordner (" +
                                                num(named_ok) + ")");

    // 2. PAK-Variante: 280(gebiet, raum, n) und Raumfeld +4 des eigenen Raums; n > 0 verlangt rep<n>.pak.
    size_t variants = 0, variants_ok = 0;
    auto check_variant = [&](const std::string& room, int32_t n, const std::string& where) {
        if (n <= 0) return;
        ++variants;
        bool ok = false;
        for (const std::string& p : data.room_paks(room))
            if (lower(p).find("rep" + std::to_string(n) + ".pak") != std::string::npos) ok = true;
        if (ok)
            ++variants_ok;
        else
            std::printf("     %s: %s Variante %d ohne rep%d.pak\n", where.c_str(), room.c_str(), n, n);
    };
    for (const CallRec& c : s.calls)
        if (c.fn == 280 && c.args[0].kind == Arg::Str && c.args[1].kind == Arg::Str && c.args[2].kind == Arg::Int)
            check_variant(room_key(c.args[0].text, c.args[1].text), c.args[2].value, c.file);
    std::map<uint32_t, size_t> scene_offsets;
    for (auto& [room, off, v] : s.scene_writes) {
        ++scene_offsets[off];
        if (off == 4 && !room.empty()) check_variant(room, v, "Raumfeld +4 in " + room);
    }
    std::string offs;
    for (auto& [o, n] : scene_offsets) offs += " +" + num(o) + ":" + num(n);
    std::printf("     Zuweisungen an Raumfelder (Zeiger 9, Versatz:Anzahl):%s\n", offs.c_str());
    check(variants >= 17 && variants == variants_ok,
          "PAK-Variante: alle " + num(variants) + " Werte n > 0 von Funktion 280 und Raumfeld +4 haben rep<n>.pak (" +
              num(variants_ok) + ")");
    std::set<std::string> rep_rooms, rep_set;
    for (const std::string& r : rooms)
        if (data.room_paks(r).size() > 1) rep_rooms.insert(r);
    for (const CallRec& c : s.calls)
        if (c.fn == 280 && c.args[0].kind == Arg::Str && c.args[1].kind == Arg::Str)
            rep_set.insert(room_key(c.args[0].text, c.args[1].text));
    for (auto& [room, off, v] : s.scene_writes)
        if (off == 4 && v > 0) rep_set.insert(room);
    std::string never;
    size_t switched = 0;
    for (const std::string& r : rep_rooms) {
        if (rep_set.count(r))
            ++switched;
        else
            never += " " + r;
    }
    std::printf("     Räume mit rep*.pak: %zu, davon von Skripten umgeschaltet: %zu; nie umgeschaltet:%s\n",
                rep_rooms.size(), switched, never.c_str());

    // 3. Filme: 203(name) nennt eine Datei in silver/intro.
    size_t movies = 0, movies_ok = 0;
    for (const CallRec& c : s.calls)
        if (c.fn == 203) {
            ++movies;
            if (c.args[0].kind == Arg::Str && intro.count(lower(c.args[0].text))) ++movies_ok;
            std::printf("     Film: %s spielt %s\n", c.room.c_str(), c.args[0].text.c_str());
        }
    check(movies == 4 && movies_ok == 4, "Filme: alle " + num(movies) +
                                             " Aufrufe von 203 nennen eine Datei in "
                                             "silver/intro (" +
                                             num(movies_ok) + ")");

    // 4. Raumwechsel 230(gebiet, raum, &lage, art): Ziel ist ein Raumordner, die Lage liegt auf einem Boden.
    std::map<std::string, NavMesh> meshes;
    auto mesh_of = [&](const std::string& room) -> const NavMesh& {
        auto it = meshes.find(room);
        if (it != meshes.end()) return it->second;
        std::vector<uint8_t> file = read_file(data.room_pak(room));
        RoomPak pak = parse_room_pak(view(file));
        RoomData rd = parse_room_data(pak);
        RoomWalkData w = parse_room_walk(rd.geometry);
        return meshes.emplace(room, NavMesh(rd.geometry, w)).first->second;
    };
    std::map<std::string, std::set<std::string>> script_edges;  // Raum -> Ziele aus 230 und 193
    size_t jumps = 0, jumps_named = 0, on_floor = 0, near_floor = 0;
    std::map<int32_t, size_t> kinds;
    for (const CallRec& c : s.calls) {
        if (c.fn != 230 && c.fn != 193) continue;
        int zi = c.fn == 230 ? 0 : 1;
        const Arg& z = c.args[zi];
        const Arg& r = c.args[zi + 1];
        if (z.kind != Arg::Str || r.kind != Arg::Str) continue;
        std::string target = room_key(z.text, r.text);
        if (!c.room.empty()) script_edges[c.room].insert(target);
        if (c.fn != 230) continue;
        ++jumps;
        if (c.args[3].kind == Arg::Int) ++kinds[c.args[3].value];
        if (!rooms.count(target) || c.args[2].kind == Arg::Str) continue;
        ++jumps_named;
        if (c.args[2].kind != Arg::Addr) continue;
        const ScriptFile& f = *c.sf;
        if (c.args[2].word + 2 >= f.data_words()) continue;
        Vec3 p{float(f.data_word(c.args[2].word)), float(f.data_word(c.args[2].word + 1)),
               float(f.data_word(c.args[2].word + 2))};
        Vec3 g;
        if (!mesh_of(target).ground(p, g)) continue;
        float d = std::sqrt((g.x - p.x) * (g.x - p.x) + (g.y - p.y) * (g.y - p.y) + (g.z - p.z) * (g.z - p.z));
        if (d <= 30.0f) ++on_floor;
        if (d <= 150.0f) ++near_floor;
        if (d > 30.0f || std::getenv("SILVER_SURVEY"))
            std::printf("     230 %s -> %s (%d, %d, %d) Abstand zum Boden %.0f, Art %d\n", c.room.c_str(),
                        target.c_str(), int(p.x), int(p.y), int(p.z), d, c.args[3].value);
    }
    std::string ks;
    for (auto& [k, n] : kinds) ks += " " + std::to_string(k) + ":" + num(n);
    std::printf(
        "     Raumwechsel 230: %zu Aufrufe, %zu mit festem Ziel und Lage, davon %zu auf einem Boden (30), "
        "%zu nahe (150); viertes Argument:%s\n",
        jumps, jumps_named, on_floor, near_floor, ks.c_str());
    check(jumps == 45 && on_floor * 10 >= jumps_named * 9,
          "Raumwechsel 230: die Lage liegt bei mindestens 90 % auf einem Boden des Zielraums (" + num(on_floor) +
              " von " + num(jumps_named) + ")");

    // 4b. Raumzustände: viertes Argument von 230 und drittes von 278 sind Werte, die das Skript des Zielraums für
    // room_state abfragt (switch-Fall oder "== n"). 279 schreibt is_room_cleared eines anderen Raums: jeder Raum,
    // der is_room_cleared mit 2 vergleicht, bekommt von 279 den Wert 2.
    auto state_hits = [&](uint32_t fn, int zi, int vi, size_t& total, size_t& hits) {
        total = hits = 0;
        for (const CallRec& c : s.calls) {
            if (c.fn != fn || c.args[zi].kind != Arg::Str || c.args[zi + 1].kind != Arg::Str ||
                c.args[vi].kind != Arg::Int)
                continue;
            ++total;
            const std::string target = room_key(c.args[zi].text, c.args[zi + 1].text);
            if (s.state_values[target].count(c.args[vi].value))
                ++hits;
            else if (std::getenv("SILVER_SURVEY"))
                std::printf("     %u %s -> %s Zustand %d: im Zielskript nicht abgefragt\n", fn, c.room.c_str(),
                            target.c_str(), c.args[vi].value);
        }
    };
    size_t t230 = 0, h230 = 0, t278 = 0, h278 = 0;
    state_hits(230, 0, 3, t230, h230);
    state_hits(278, 0, 2, t278, h278);
    std::printf("     Zielzustand im Zielskript abgefragt: 230 %zu von %zu, 278 %zu von %zu\n", h230, t230, h278, t278);
    check(t230 >= 40 && h230 * 10 >= t230 * 9 && h278 * 10 >= t278 * 8,
          "Raumzustand: viertes Argument von 230 ist ein room_state des Zielraums (" + num(h230) + " von " + num(t230) +
              "), drittes von 278 (" + num(h278) + " von " + num(t278) + ")");
    std::set<std::string> cleared2, set2;
    for (auto& [room, vals] : s.cleared_values)
        if (vals.count(2)) cleared2.insert(room);
    std::map<int32_t, size_t> v279;
    for (const CallRec& c : s.calls)
        if (c.fn == 279 && c.args[2].kind == Arg::Int) {
            ++v279[c.args[2].value];
            if (c.args[2].value == 2 && c.args[0].kind == Arg::Str && c.args[1].kind == Arg::Str)
                set2.insert(room_key(c.args[0].text, c.args[1].text));
        }
    bool subset = !cleared2.empty();
    for (const std::string& r : cleared2) subset = subset && set2.count(r);
    std::string vs;
    for (auto& [v, n] : v279) vs += " " + std::to_string(v) + ":" + num(n);
    std::printf("     279 Werte:%s; Räume mit is_room_cleared == 2: %zu\n", vs.c_str(), cleared2.size());
    check(subset, "279: alle " + num(cleared2.size()) +
                      " Räume, die is_room_cleared mit 2 vergleichen, bekommen von 279 den Wert 2");

    // 5. Weltkarte levels/map.sct: Datenwort 0 beginnt die Tabelle (9 Wörter je Ort, Ende -1), Zeiger auf Gebiet,
    // Raum, Name; Wort 2 Ankunftsausgang, Wort 5 und 6 Lage auf der Karte (Pixel).
    std::set<std::string> map_rooms;
    for (auto& [rel, f] : files) {
        if (rel != "levels/map.sct") continue;
        size_t ok = 0, n = 0;
        for (uint32_t w = 0; w + 9 <= f.data_words() && f.data_word(w) != -1; w += 9, ++n) {
            std::string zone, room, name;
            bool good = data_text(f, uint32_t(f.data_word(w)), zone) &&
                        data_text(f, uint32_t(f.data_word(w + 1)), room) &&
                        data_text(f, uint32_t(f.data_word(w + 3)), name);
            std::string key = room_key(zone, room);
            if (good && rooms.count(key)) {
                ++ok;
                map_rooms.insert(key);
            }
            if (std::getenv("SILVER_SURVEY"))
                std::printf("     Karte %2zu: %-20s Ankunft %d, %-9s (%d, %d)\n", n, key.c_str(), f.data_word(w + 2),
                            name.c_str(), f.data_word(w + 5), f.data_word(w + 6));
        }
        check(n == 29 && ok == 29, "Weltkarte: 29 Orte, alle mit Raumordner (" + num(ok) + " von " + num(n) + ")");
    }

    // 6. Erreichbarkeit: Ausgänge, dann zusätzlich Skript-Raumwechsel (230, 193).
    // Ausgänge des Haupt-PAK und, getrennt, der Varianten rep<n>.pak (Funktion 280 schaltet sie um).
    std::map<std::string, std::set<std::string>> exits, variant_exits;
    for (const std::string& room : rooms) {
        exits[room];
        const std::string main_pak = data.room_pak(room);
        for (const std::string& pak_path : data.room_paks(room)) {
            std::vector<uint8_t> file = read_file(pak_path);
            RoomPak pak = parse_room_pak(view(file));
            RoomData rd = parse_room_data(pak);
            RoomWalkData w = parse_room_walk(rd.geometry);
            auto& out = same_file(pak_path, main_pak) ? exits[room] : variant_exits[room];
            for (const RoomExit& e : room_exits(rd.geometry, w, levels))
                if (!e.target.empty()) out.insert(e.target);
        }
    }
    // Stufe 0: Ausgänge; 1: dazu Skript-Raumwechsel (230, 193); 2: dazu Ausgänge der PAK-Varianten.
    auto reach = [&](int level) {
        std::set<std::string> seen{"verdante/davhouse"};
        std::queue<std::string> todo;
        todo.push("verdante/davhouse");
        while (!todo.empty()) {
            std::string r = todo.front();
            todo.pop();
            std::set<std::string> next = exits[r];
            if (level >= 1)
                for (const std::string& t : script_edges[r]) next.insert(t);
            if (level >= 2)
                for (const std::string& t : variant_exits[r]) next.insert(t);
            for (const std::string& t : next)
                if (rooms.count(t) && seen.insert(t).second) todo.push(t);
        }
        return seen;
    };
    std::set<std::string> by_exits = reach(0), by_scripts = reach(1), by_all = reach(2);
    std::map<std::string, std::array<size_t, 4>> zones;
    for (const std::string& r : rooms) {
        auto& z = zones[r.substr(0, r.find('/'))];
        ++z[0];
        if (by_exits.count(r)) ++z[1];
        if (by_scripts.count(r)) ++z[2];
        if (by_all.count(r)) ++z[3];
    }
    std::printf(
        "     Erreichbar vom Start: über Ausgänge %zu, mit Skript-Raumwechseln (230, 193) %zu, mit Ausgängen der "
        "PAK-Varianten %zu von %zu\n",
        by_exits.size(), by_scripts.size(), by_all.size(), rooms.size());
    for (auto& [z, n] : zones)
        std::printf("       %-9s Ausgänge %3zu, +Skript %3zu, +Varianten %3zu von %3zu\n", z.c_str(), n[1], n[2], n[3],
                    n[0]);
    // Eingänge in Gebiete, die über Ausgänge nicht erreichbar sind: Kanten aus anderen Gebieten.
    std::string gates;
    for (auto& [from, ts] : exits)
        for (const std::string& t : ts) {
            std::string zf = from.substr(0, from.find('/')), zt = t.substr(0, t.find('/'));
            if (zf != zt && zones[zt][1] == 0) gates.append(" ").append(from).append("->").append(t);
        }
    for (auto& [from, ts] : variant_exits)
        for (const std::string& t : ts) {
            std::string zf = from.substr(0, from.find('/')), zt = t.substr(0, t.find('/'));
            if (zf != zt && zones[zt][1] == 0) gates.append(" ").append(from).append("~>").append(t);
        }
    for (auto& [from, ts] : script_edges)
        for (const std::string& t : ts) {
            std::string zt = t.substr(0, t.find('/'));
            if (zones[zt][1] == 0 && from.substr(0, from.find('/')) != zt)
                gates.append(" ").append(from).append("=>").append(t);
        }
    std::printf("     Wege in Gebiete ohne Ausgang vom Start (-> Ausgang, ~> Ausgang einer Variante, => Skript):%s\n",
                gates.c_str());
    if (std::getenv("SILVER_SURVEY")) {
        std::string missing, gained;
        for (const std::string& r : rooms) {
            int zi = 0, ri = 0;
            if (!by_all.count(r)) missing += " " + r + (levels.find(r, zi, ri) ? "" : "(nicht in levels.sct)");
            if (by_all.count(r) && !by_scripts.count(r)) gained += " " + r;
        }
        std::printf("     erst über Varianten erreichbar:%s\n", gained.c_str());
        for (auto* m : {&exits, &variant_exits})
            for (auto& [from, ts] : *m)
                for (const std::string& t : ts)
                    if (from.substr(0, from.find('/')) != t.substr(0, t.find('/')))
                        std::printf("     Gebietsgrenze %s %s %s\n", from.c_str(), m == &exits ? "->" : "~>",
                                    t.c_str());
        std::printf("     weiterhin nicht erreichbar:%s\n", missing.c_str());
        for (auto& [from, ts] : variant_exits)
            for (const std::string& t : ts)
                if (!exits[from].count(t)) std::printf("     Variante %s ~> %s\n", from.c_str(), t.c_str());
    }
    size_t lost = 0;
    for (const std::string& r : rooms) {
        int zi = 0, ri = 0;
        if (!by_all.count(r) && levels.find(r, zi, ri)) ++lost;
    }
    check(lost == 2, "Erreichbarkeit: von den Raumordnern in levels.sct bleiben nur " + num(lost) +
                         " unerreichbar (lmetalon/boarbod2, rain/cloud_rd)");
    check(by_scripts.size() > by_exits.size() && by_all.size() >= by_scripts.size(),
          "Erreichbarkeit: Skript-Raumwechsel erschließen weitere Räume (" + num(by_scripts.size()) + " statt " +
              num(by_exits.size()) + ", mit Varianten " + num(by_all.size()) + ")");

    // 7. Mit SILVER_SURVEY: Argumentarten je Funktion (für docs/funktionen.tsv).
    if (std::getenv("SILVER_SURVEY")) {
        std::map<uint32_t, std::vector<const CallRec*>> by_fn;
        for (const CallRec& c : s.calls) by_fn[c.fn].push_back(&c);
        for (auto& [fn, cs] : by_fn) {
            std::set<std::string> fs;
            size_t used = 0;
            for (const CallRec* c : cs) {
                fs.insert(c->file);
                if (c->value) ++used;
            }
            std::string line = "     fn " + std::to_string(fn) + ": " + num(cs.size()) + " Aufrufe, " + num(fs.size()) +
                               " Dateien, Rückgabe genutzt " + num(used);
            for (size_t i = 0; i < cs[0]->args.size(); ++i) {
                std::map<std::string, size_t> k;
                for (const CallRec* c : cs) ++k[describe(c->args[i])];
                line += "; a" + num(i) + ":";
                for (auto& [n, c] : k) line += " " + n + "=" + num(c);
            }
            std::printf("%s\n", line.c_str());
        }
    }
}
