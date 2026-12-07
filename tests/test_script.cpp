// Raumskripte .sct: alle Dateien lesen, Aufbau und Gegenproben gegen die Übersetzungen von silver-sct
// (out/*.tsct, nur gelesen). Stand der Zahlen: docs/module-script.md.
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

#include "assets/game_data.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

std::string file_name(const std::string& path) {
    return path.substr(path.find_last_of("\\/") + 1);
}

// Zählt Bausteine über alle Skripte (verschachtelte Skripte von black_in nur einmal, über ihren Elternblock).
struct Counts {
    size_t stmts = 0, calls = 0, run_script = 0, ifs = 0, elses = 0, whiles = 0, switches = 0, cases = 0, defaults = 0,
           breaks = 0, returns = 0, increments = 0, decrements = 0, assigns = 0, game_vars = 0, func_refs = 0,
           logic = 0, blocks = 0;
    size_t dangling_elses = 0;                  // Else, vor dem keine If-Anweisung steht
    size_t max_cases = 0;                       // größte Fallzahl eines Switch
    std::map<uint32_t, size_t> game_var_kinds;  // Art 2 mit a != 0 zählt als 1002
    std::map<uint32_t, size_t> functions;       // Aufrufe je Funktionsnummer

    void expr(const ScriptExpr& e) {
        for (const ScriptExprItem& it : e.items) {
            if (it.kind == ScriptItemKind::Operand) operand(it.operand);
            if (it.kind == ScriptItemKind::Logic) ++logic;
            for (const ScriptExpr& r : it.rhs) expr(r);
        }
    }
    void operand(const ScriptOperand& o) {
        if (o.kind == ScriptOperandKind::Call) {
            ++calls;
            ++functions[o.value];
        }
        if (o.kind == ScriptOperandKind::FuncRef) ++func_refs;
        if (o.kind == ScriptOperandKind::GameVar) {
            ++game_vars;
            ++game_var_kinds[o.value == 2 && o.a != 0 ? 1002 : o.value];
        }
        for (const ScriptExpr& a : o.args) expr(a);
    }
    void stmts_of(const std::vector<ScriptStmt>& body) {
        for (size_t i = 0; i < body.size(); ++i) {
            const ScriptStmt& s = body[i];
            ++stmts;
            switch (s.kind) {
                case ScriptStmtKind::Block:
                    ++blocks;
                    break;
                case ScriptStmtKind::If:
                    ++ifs;
                    break;
                case ScriptStmtKind::Else:
                    ++elses;
                    if (i == 0 || body[i - 1].kind != ScriptStmtKind::If) ++dangling_elses;
                    break;
                case ScriptStmtKind::While:
                    ++whiles;
                    break;
                case ScriptStmtKind::Switch:
                    ++switches;
                    cases += s.cases.size();
                    if (s.cases.size() > max_cases) max_cases = s.cases.size();
                    defaults += s.default_stmt >= 0 ? 1 : 0;
                    break;
                case ScriptStmtKind::Break:
                    ++breaks;
                    break;
                case ScriptStmtKind::Return:
                    ++returns;
                    break;
                case ScriptStmtKind::RunScript:
                    ++run_script;
                    break;
                case ScriptStmtKind::Call:
                    break;
                case ScriptStmtKind::Assign:
                    if (s.assign == ScriptAssignOp::Increment)
                        ++increments;
                    else if (s.assign == ScriptAssignOp::Decrement)
                        ++decrements;
                    else
                        ++assigns;
                    break;
            }
            if (s.kind == ScriptStmtKind::Call || s.kind == ScriptStmtKind::Assign) operand(s.target);
            expr(s.expr);
            stmts_of(s.body);
        }
    }
    void file(const ScriptFile& f) {
        for (const Script& s : f.scripts)
            if (s.parent < 0) stmts_of(s.body);
    }
};

ScriptFile load(const GameData& data, const char* rel) {
    return parse_script(view(read_file(data.path(rel))));
}

}  // namespace

SILVER_TEST_DATA(script_files) {
    GameData data(game_dir);
    std::vector<std::string> files = data.find("sct");
    size_t bad = 0, scripts = 0, links = 0;
    std::set<std::string> without_checksum, with_nested, with_dangling_else;
    std::map<size_t, size_t> script_counts;  // Skriptzahl (ab 3 zusammengefasst) -> Dateien
    Counts total;
    for (const std::string& path : files) {
        try {
            std::vector<uint8_t> bytes = read_file(path);
            ScriptFile f = parse_script(view(bytes));
            // Größen und Ende (der Leser prüft sie schon, hier noch einmal ausdrücklich).
            size_t base = f.header.has_checksum ? 4 : 0;
            if (base + f.header.end_offset != bytes.size()) throw std::runtime_error("Ende trifft die Datei nicht");
            if (f.data.size() != f.header.data_size) throw std::runtime_error("Datengröße");
            if (f.code_links.size() + f.data_links.size() != f.header.link_count)
                throw std::runtime_error("Verweiszahl");
            if (!f.header.has_checksum) without_checksum.insert(file_name(path));
            for (const Script& s : f.scripts)
                if (s.parent >= 0) with_nested.insert(file_name(path));
            scripts += f.scripts.size();
            links += f.header.link_count;
            ++script_counts[f.scripts.size() < 3 ? f.scripts.size() : 3];
            size_t dangling = total.dangling_elses;
            total.file(f);
            if (total.dangling_elses != dangling) with_dangling_else.insert(file_name(path));
        } catch (const std::exception& e) {
            if (++bad <= 12) std::printf("     %s: %s\n", path.c_str(), e.what());
        }
    }
    check(files.size() == 461, "sct: " + std::to_string(files.size()) + " Dateien gefunden (erwartet 461)");
    check(bad == 0, "sct: alle lesbar (" + std::to_string(bad) + " Fehler)");
    check(without_checksum == std::set<std::string>{"swampy.sct"},
          "ohne Prüfsummenwort nur swampy.sct (" + std::to_string(without_checksum.size()) + ")");
    check(with_nested == std::set<std::string>{"black_in.sct"},
          "verschachtelte Skripte nur in black_in.sct (" + std::to_string(with_nested.size()) + ")");
    check(total.blocks == 8, "Blöcke als Anweisung: " + std::to_string(total.blocks) + " (die 8 Skripte in black_in)");
    // Else ohne If unmittelbar davor: in la_conec.sct und steproom.sct steht nach dem If-Block noch ein Aufruf
    // (silver-sct gibt es genauso aus). Wie das Original das auswertet, ist offen.
    check(with_dangling_else == std::set<std::string>{"la_conec.sct", "steproom.sct"} && total.dangling_elses == 2,
          "Else ohne If davor nur in la_conec.sct und steproom.sct (" + std::to_string(total.dangling_elses) + ")");
    check(total.func_refs == 2, "Funktionsverweise 0 8: " + std::to_string(total.func_refs) + " (havenadd.sct)");
    std::printf("     %zu Skripte, %zu Verweise, %zu Anweisungen\n", scripts, links, total.stmts);
    for (const auto& c : script_counts)
        std::printf("     %zu%s Skripte: %zu Dateien\n", c.first, c.first == 3 ? "+" : "", c.second);
    std::printf(
        "     Aufrufe %zu, Skriptaufrufe %zu, if %zu, else %zu, while %zu, switch %zu (Fälle %zu, Sonst %zu),"
        " break %zu, return %zu\n",
        total.calls, total.run_script, total.ifs, total.elses, total.whiles, total.switches, total.cases,
        total.defaults, total.breaks, total.returns);
    std::printf("     Zuweisungen %zu, ++ %zu, -- %zu, logisch %zu, Spielvariablen %zu\n", total.assigns,
                total.increments, total.decrements, total.logic, total.game_vars);
    for (const auto& k : total.game_var_kinds) std::printf("     Spielvariable Art %u: %zu\n", k.first, k.second);
    check(total.game_var_kinds.count(1002) == 0, "Spielvariablen der Art 2 haben immer a = 0");
    check(total.max_cases == 63,
          "größter Switch hat 63 Fälle, die Tabellen 64 Plätze (" + std::to_string(total.max_cases) + ")");
    std::printf("     %zu verschiedene Funktionen, höchste Nummer %u; Aufrufe von 24: %zu, 151: %zu, 160: %zu\n",
                total.functions.size(), total.functions.empty() ? 0u : total.functions.rbegin()->first,
                total.functions[24], total.functions[151], total.functions[160]);
}

SILVER_TEST_DATA(script_checksum_known) {
    GameData data(game_dir);
    std::vector<uint8_t> albert = read_file(data.path("chars/albert/albert.sct"));
    check(albert.size() == 808, "albert.sct hat 808 Byte");
    check(script_checksum(view(albert)) == 0x53da, "Prüfsumme von albert.sct ist 0x53da (erstes Wort)");
}

// Gegenprobe gegen silver-sct out/boilarea.tsct: 20 Skripte (on_load, infinite_loop, on_exit, SCRIPT_3 bis 19),
// 80 "call", 20 "execute SCRIPT", 6 "switch(" mit 24 "case" und 1 "default", 35 "if(", 1 "else", 25 "break",
// 24 "++", kein "while". Einzige Abweichung: SCRIPT_17 zeigt dort einen leeren Switch, in der Datei hat er aber
// 3 Fälle (1 und 2 springen auf dieselbe Anweisung) mit 2 Aufrufen und 2 break. Hier also 82 Aufrufe, 27 Fälle,
// 27 break; SCRIPT_17 wird unten einzeln geprüft.
SILVER_TEST_DATA(script_boilarea) {
    GameData data(game_dir);
    ScriptFile f = load(data, "levels/gno/boilarea/boilarea.sct");
    Counts c;
    c.file(f);
    check(f.scripts.size() == 20, "boilarea: 20 Skripte (" + std::to_string(f.scripts.size()) + ")");
    check(c.calls == 80 + 2, "boilarea: 82 Funktionsaufrufe (" + std::to_string(c.calls) + ")");
    check(c.run_script == 20, "boilarea: 20 Skriptaufrufe (" + std::to_string(c.run_script) + ")");
    check(c.switches == 6 && c.cases == 24 + 3 && c.defaults == 1,
          "boilarea: 6 switch, 27 Fälle, 1 Sonst (" + std::to_string(c.switches) + ", " + std::to_string(c.cases) +
              ", " + std::to_string(c.defaults) + ")");
    check(c.ifs == 35 && c.elses == 1,
          "boilarea: 35 if, 1 else (" + std::to_string(c.ifs) + ", " + std::to_string(c.elses) + ")");
    check(c.breaks == 25 + 2 && c.increments == 24 && c.whiles == 0, "boilarea: 27 break, 24 ++, kein while (" +
                                                                         std::to_string(c.breaks) + ", " +
                                                                         std::to_string(c.increments) + ")");

    // on_load: "if(gamevar is_room_cleared) { execute SCRIPT_18 } else { switch(gamevar room_state) {case 1 ...} }"
    const std::vector<ScriptStmt>& load_body = f.scripts[0].body;
    bool ok =
        load_body.size() == 6 && load_body[4].kind == ScriptStmtKind::If && load_body[5].kind == ScriptStmtKind::Else;
    if (ok) {
        const ScriptStmt& sw = load_body[5].body.at(0);
        ok = load_body[4].body.at(0).kind == ScriptStmtKind::RunScript && load_body[4].body[0].script == 18 &&
             sw.kind == ScriptStmtKind::Switch && sw.cases.size() == 5 && sw.cases[0].value == 1 &&
             sw.cases[4].value == 0 && sw.default_stmt == -1 &&
             sw.body.at(sw.cases[0].stmt).kind == ScriptStmtKind::RunScript && sw.body[sw.cases[0].stmt].script == 10 &&
             sw.body.at(sw.cases[3].stmt).kind == ScriptStmtKind::If;
    }
    check(ok, "boilarea: Aufbau von on_load wie in boilarea.tsct");
    // SCRIPT_17: switch(gamevar room_state) { case 1: case 2: Aufruf 0xa0; break; case 3: Aufruf 0xa0; break; }
    const ScriptStmt& s17 = f.scripts[17].body.at(2);
    ok = s17.kind == ScriptStmtKind::Switch && s17.cases.size() == 3 && s17.cases[0].stmt == s17.cases[1].stmt &&
         s17.body.size() == 4 && s17.body[s17.cases[0].stmt].kind == ScriptStmtKind::Call &&
         s17.body[s17.cases[0].stmt].target.value == 0xa0 && s17.body.at(s17.cases[2].stmt).target.value == 0xa0;
    check(ok, "boilarea: SCRIPT_17 hat einen Switch mit 3 Fällen, 1 und 2 teilen den Sprung");
    // Erster Aufruf von SCRIPT_16: char_walk_to(var njanbook, int -758, int -481, int 1401), laut silver-sct
    // docs/catalog/functions.md Funktion 24.
    const ScriptStmt& walk = f.scripts[16].body.at(0).body.at(0);
    ok = walk.kind == ScriptStmtKind::Call && walk.target.value == 24 && walk.target.args.size() == 4 &&
         walk.target.args[1].items.at(0).value == -758 && walk.target.args[2].items.at(0).value == -481 &&
         walk.target.args[3].items.at(0).value == 1401;
    check(ok, "boilarea: SCRIPT_16 ruft char_walk_to mit -758, -481, 1401");
    // Zeichenketten der Aufrufe stehen im Datenabschnitt, "gno" und "boilintr" (func_c0 in on_load, case 4).
    const ScriptStmt& sw = load_body.at(5).body.at(0);
    const ScriptStmt& c4 = sw.body.at(sw.cases[3].stmt);
    const ScriptOperand& fn = c4.expr.items.at(0).operand;
    ok = fn.kind == ScriptOperandKind::Call && fn.negated && fn.value == 0xc0 && fn.args.size() == 3 &&
         f.data_string(fn.args[1].items.at(0).operand.value) == "gno" &&
         f.data_string(fn.args[2].items.at(0).operand.value) == "boilintr";
    check(ok, "boilarea: !func_c0(101, \"gno\", \"boilintr\") mit Zeichenketten aus den Daten");
}

// Gegenprobe albert.tsct: 2 Skripte, 13 Spielvariablen, keine Aufrufe; Daten mit Zeigern auf "cough" usw.
SILVER_TEST_DATA(script_albert) {
    GameData data(game_dir);
    ScriptFile f = load(data, "chars/albert/albert.sct");
    Counts c;
    c.file(f);
    check(f.scripts.size() == 2 && c.calls == 0 && c.game_vars == 13,
          "albert: 2 Skripte, keine Aufrufe, 13 Spielvariablen (" + std::to_string(c.game_vars) + ")");
    check(f.data_links == std::vector<uint32_t>{0, 6, 12, 18, 34} && f.code_links == std::vector<uint32_t>{0x93},
          "albert: Verweise 0xc0 auf Datenwort 0, 6, 12, 18, 34 und 0x40 auf Codewort 0x93");
    check(f.data_string(uint32_t(f.data_word(0))) == "cough" && f.data_string(uint32_t(f.data_word(6))) == "taichi" &&
              f.data_string(uint32_t(f.data_word(12))) == "scratch2" &&
              f.data_string(uint32_t(f.data_word(18))) == "oldvbob",
          "albert: Datenzeiger führen auf cough, taichi, scratch2, oldvbob");
}

// levels/map.sct: ein Skript, Daten sind die Kartenorte (laut map.tsct je 9 Wörter: Gebiet, Raum, ?, Name, ...).
SILVER_TEST_DATA(script_map) {
    GameData data(game_dir);
    ScriptFile f = load(data, "levels/map.sct");
    check(f.scripts.size() == 1, "map: 1 Skript");
    auto str = [&](uint32_t w) { return f.data_string(uint32_t(f.data_word(w))); };
    check(
        str(0) == "haven" && str(1) == "h_campbt" && str(3) == "REB_CAMP" && str(9) == "haven" && str(10) == "h_orout",
        "map: erste Kartenorte haven/h_campbt REB_CAMP, haven/h_orout");
    size_t records = 0;
    while (records * 9 < f.data_words() && f.data_word(uint32_t(records * 9)) != -1) ++records;
    check(records == 29, "map: 29 Kartenorte bis zur -1 (" + std::to_string(records) + ")");
}

SILVER_TEST_DATA(script_errors) {
    // Kaputte Eingaben werfen runtime_error mit Meldung statt abzustürzen.
    GameData data(game_dir);
    std::vector<uint8_t> bytes = read_file(data.path("chars/albert/albert.sct"));
    auto fails = [](const std::vector<uint8_t>& b) {
        try {
            parse_script(view(b));
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    std::vector<uint8_t> cut(bytes.begin(), bytes.end() - 4);
    std::vector<uint8_t> flipped = bytes;
    flipped[0x40] ^= 1;
    std::vector<uint8_t> bad_op = bytes;
    bad_op[0x2c] = 0x55;                           // erstes Wort der ersten Anweisung
    uint32_t sum = script_checksum(view(bad_op));  // Prüfsumme nachziehen, damit der Befehl selbst scheitert
    std::memcpy(bad_op.data(), &sum, 4);
    check(fails(cut) && fails(flipped) && fails(bad_op) && fails({}), "kaputte SCT werfen runtime_error");
}
