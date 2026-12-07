// Skript-Interpreter (engine/script): Ausdrücke und Kontrollfluss an selbstgebauten Programmen, Warten über
// mehrere Takte, Spielvariablen je Raum und Objekt, alle 461 Dateien gegen die NullApi, Funktionstabelle gegen
// Katalog und Dateien. Stand und Belege: docs/module-vm.md.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include "assets/game_data.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "script/functions.h"
#include "script/game_vars.h"
#include "script/null_api.h"
#include "script/vm.h"

using namespace silver;
using silver::test::check;

namespace {

// ---- Bausteine für kleine Programme (Anweisungsbaum wie aus parse_script) ----

ScriptExprItem I(int32_t v) {
    ScriptExprItem it;
    it.kind = ScriptItemKind::Int;
    it.value = v;
    return it;
}
ScriptExprItem Op(ScriptItemKind k, int32_t op) {
    ScriptExprItem it;
    it.kind = k;
    it.value = op;
    return it;
}
ScriptExprItem Add() {
    return Op(ScriptItemKind::Arith, 1);
}
ScriptExprItem Sub() {
    return Op(ScriptItemKind::Arith, 2);
}
ScriptExprItem Mul() {
    return Op(ScriptItemKind::Arith, 3);
}
ScriptExprItem Div() {
    return Op(ScriptItemKind::Arith, 4);
}
ScriptExprItem Mod() {
    return Op(ScriptItemKind::Arith, 5);
}
ScriptExprItem Eq() {
    return Op(ScriptItemKind::Compare, 2);
}
ScriptExprItem Lt() {
    return Op(ScriptItemKind::Compare, 4);
}
ScriptExprItem Gt() {
    return Op(ScriptItemKind::Compare, 5);
}

ScriptExpr E(std::vector<ScriptExprItem> items) {
    ScriptExpr e;
    e.items = std::move(items);
    return e;
}
ScriptExprItem Logic(int32_t op, ScriptExpr rhs) {
    ScriptExprItem it = Op(ScriptItemKind::Logic, op);
    it.rhs.push_back(std::move(rhs));
    return it;
}

ScriptOperand Opd(ScriptOperandKind k, uint32_t v) {
    ScriptOperand o;
    o.kind = k;
    o.value = v;
    return o;
}
ScriptOperand VarO(uint32_t d) {
    return Opd(ScriptOperandKind::Var, d);
}
ScriptOperand IdxO(uint32_t d, ScriptExpr i) {
    ScriptOperand o = Opd(ScriptOperandKind::Index, d);
    o.args.push_back(std::move(i));
    return o;
}
ScriptOperand GvO(uint32_t kind, uint32_t a, uint32_t b) {
    ScriptOperand o = Opd(ScriptOperandKind::GameVar, kind);
    o.a = a;
    o.b = b;
    o.size = 4;
    return o;
}
ScriptOperand CallO(uint32_t fn, std::vector<ScriptExpr> args) {
    ScriptOperand o = Opd(ScriptOperandKind::Call, fn);
    o.args = std::move(args);
    return o;
}
ScriptExprItem Val(ScriptOperand o, bool negated = false) {
    ScriptExprItem it;
    it.kind = ScriptItemKind::Operand;
    it.operand = std::move(o);
    it.operand.negated = negated;
    return it;
}
ScriptExprItem V(uint32_t d) {
    return Val(VarO(d));
}
ScriptExprItem Addr(uint32_t d) {
    return Val(Opd(ScriptOperandKind::AddrOf, d));
}

ScriptStmt St(ScriptStmtKind k) {
    ScriptStmt s;
    s.kind = k;
    return s;
}
ScriptStmt Assign(ScriptOperand target, ScriptAssignOp op, ScriptExpr e = ScriptExpr()) {
    ScriptStmt s = St(ScriptStmtKind::Assign);
    s.target = std::move(target);
    s.assign = op;
    s.expr = std::move(e);
    return s;
}
ScriptStmt Set(uint32_t d, ScriptExpr e) {
    return Assign(VarO(d), ScriptAssignOp::Set, std::move(e));
}
ScriptStmt Inc(uint32_t d) {
    return Assign(VarO(d), ScriptAssignOp::Increment);
}
ScriptStmt Body(ScriptStmtKind k, ScriptExpr e, std::vector<ScriptStmt> body) {
    ScriptStmt s = St(k);
    s.expr = std::move(e);
    s.body = std::move(body);
    return s;
}
ScriptStmt If(ScriptExpr e, std::vector<ScriptStmt> body) {
    return Body(ScriptStmtKind::If, std::move(e), std::move(body));
}
ScriptStmt Else(std::vector<ScriptStmt> body) {
    return Body(ScriptStmtKind::Else, ScriptExpr(), std::move(body));
}
ScriptStmt While(ScriptExpr e, std::vector<ScriptStmt> body) {
    return Body(ScriptStmtKind::While, std::move(e), std::move(body));
}
ScriptStmt Switch(ScriptExpr e, std::vector<ScriptCase> cases, int32_t dflt, std::vector<ScriptStmt> body) {
    ScriptStmt s = Body(ScriptStmtKind::Switch, std::move(e), std::move(body));
    s.cases = std::move(cases);
    s.default_stmt = dflt;
    return s;
}
ScriptStmt Run(uint32_t script) {
    ScriptStmt s = St(ScriptStmtKind::RunScript);
    s.script = script;
    return s;
}
ScriptStmt CallS(uint32_t fn, std::vector<ScriptExpr> args) {
    ScriptStmt s = St(ScriptStmtKind::Call);
    s.target = CallO(fn, std::move(args));
    return s;
}

ScriptFile make_file(std::vector<std::vector<ScriptStmt>> scripts, std::vector<int32_t> words,
                     std::vector<uint32_t> data_links = {}) {
    ScriptFile f;
    for (auto& body : scripts) {
        f.scripts.emplace_back();
        f.scripts.back().body = std::move(body);
    }
    f.data.resize(words.size() * 4);
    for (size_t i = 0; i < words.size(); ++i) std::memcpy(&f.data[i * 4], &words[i], 4);
    f.data_links = std::move(data_links);
    return f;
}

// Zeichnet Aufrufe auf. Funktion 1 liefert 2 * Argument, Funktion 37 verlangt Warten, solange weniger als
// wait_calls Aufrufe erfolgt sind.
class TestApi : public GameApi {
public:
    std::vector<std::pair<uint32_t, std::vector<int32_t>>> calls;
    std::vector<std::string> strings;
    int wait_calls = 0;
    int calls_37 = 0;
    int32_t unhandled(uint32_t fn, const int32_t* a, size_t n) override {
        calls.emplace_back(fn, std::vector<int32_t>(a, a + n));
        if (fn == 1 && n == 1) return a[0] * 2;
        if (fn == 2 && n == 1) strings.push_back(vm().read_string(a[0]));
        if (fn == 37 && ++calls_37 < wait_calls) vm().request_wait();
        return 0;
    }
    size_t count(uint32_t fn) const {
        size_t c = 0;
        for (auto& x : calls) c += x.first == fn;
        return c;
    }
};

std::string num(uint64_t v) {
    return std::to_string(v);
}

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

// "levels/gno/boilarea/boilarea.sct" -> Raum "gno/boilarea", Gebiet "gno"; "chars/albert/albert.sct" ->
// "chars/albert", "chars"; "levels/map.sct" -> "map", "levels".
std::pair<std::string, std::string> room_of(const std::string& path) {
    std::string p = path;
    for (char& c : p)
        if (c == '\\') c = '/';
    size_t s = p.rfind("/silver/");
    std::string rel = s == std::string::npos ? p : p.substr(s + 8);
    size_t a = rel.find('/'), b = rel.find('/', a + 1), c = rel.find('/', b + 1);
    if (rel.compare(0, 7, "levels/") == 0 && c != std::string::npos)
        return {rel.substr(a + 1, c - a - 1), rel.substr(a + 1, b - a - 1)};
    if (rel.compare(0, 6, "chars/") == 0 && b != std::string::npos) return {rel.substr(0, b), "chars"};
    return {rel.substr(rel.rfind('/') + 1, rel.rfind('.') - rel.rfind('/') - 1), rel.substr(0, a)};
}

}  // namespace

SILVER_TEST(vm_expressions) {
    // Daten: 0 = 10, 1 = 0, 2..4 = {5, 6, 7}, 5 = "gno", 6..29 Ergebnisse, 30 = Zeiger auf Wort 2 (Verweis 0xc0).
    std::vector<int32_t> words(32, 0);
    words[0] = 10;
    words[2] = 5;
    words[3] = 6;
    words[4] = 7;
    std::memcpy(&words[5], "gno", 4);
    words[30] = 2;
    std::vector<ScriptStmt> s0;
    s0.push_back(Set(10, E({I(2), Add(), I(3), Mul(), I(4)})));                   // Lesereihenfolge: 20
    s0.push_back(Set(11, E({I(7), Div(), V(1)})));                                // durch 0: 0
    s0.push_back(Set(12, E({I(1), Add(), I(1), Eq(), I(2)})));                    // 1
    s0.push_back(Set(13, E({V(1), Logic(0, E({Val(CallO(1, {E({I(4)})}))}))})));  // 0 && f(): f nicht gerufen
    s0.push_back(Set(14, E({V(0), Logic(1, E({Val(CallO(1, {E({I(5)})}))}))})));  // 10 || f(): 1, f nicht
    s0.push_back(Set(15, E({Val(VarO(1), true)})));                               // !0 = 1
    s0.push_back(Set(16, E({Val(IdxO(2, E({I(1)})))})));                          // 6
    s0.push_back(Set(17, E({Addr(5), Sub(), Addr(2)})));                          // Bytes: 12
    s0.push_back(Set(18, E({I(-7), Mod(), I(3)})));                               // -1
    s0.push_back(Set(19, E({Val(CallO(1, {E({I(21)})})), Gt(), I(41)})));         // 42 > 41: 1
    s0.push_back(Set(20, E({I(5)})));
    s0.push_back(Assign(VarO(20), ScriptAssignOp::Add, E({I(3)})));             // 8
    s0.push_back(Assign(VarO(20), ScriptAssignOp::Subtract, E({I(1)})));        // 7
    s0.push_back(Assign(VarO(20), ScriptAssignOp::Or, E({I(8)})));              // 15
    s0.push_back(Assign(VarO(20), ScriptAssignOp::And, E({I(6)})));             // 6
    s0.push_back(Inc(20));                                                      // 7
    s0.push_back(Assign(VarO(20), ScriptAssignOp::Decrement));                  // 6
    s0.push_back(Assign(IdxO(2, E({I(2)})), ScriptAssignOp::Set, E({I(70)})));  // Wort 4 = 70
    s0.push_back(Assign(GvO(2, 0, 50), ScriptAssignOp::Set, E({I(9)})));
    s0.push_back(Set(21, E({Val(GvO(2, 0, 50)), Add(), I(1)})));  // 10
    s0.push_back(Set(22, E({Val(IdxO(0, E({I(1000)})))})));       // außerhalb: 0
    s0.push_back(CallS(2, {E({Addr(5)})}));
    s0.push_back(Set(23, E({I(2147483647), Add(), I(1)})));  // Überlauf
    ScriptFile f = make_file({s0}, words, {30});
    TestApi api;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(f, "test/raum", "test");
    ScriptVm::Status st = vm.enter();
    check(st == ScriptVm::Status::Done, "vm: Skript 0 läuft durch");
    check(vm.data_var(10) == 20, "vm: 2 + 3 * 4 in Lesereihenfolge = 20 (" + std::to_string(vm.data_var(10)) + ")");
    check(vm.data_var(11) == 0 && vm.stats().div_zero == 1, "vm: Division durch 0 ergibt 0 und wird gezählt");
    check(vm.data_var(12) == 1, "vm: 1 + 1 == 2");
    check(vm.data_var(13) == 0 && vm.data_var(14) == 1 && api.count(1) == 1,
          "vm: && und || werten die rechte Seite nur bei Bedarf aus");
    check(vm.data_var(15) == 1, "vm: Negation");
    check(vm.data_var(16) == 6, "vm: Feldzugriff in Wörtern");
    check(vm.data_var(17) == 12, "vm: Adressen zählen in Bytes (" + std::to_string(vm.data_var(17)) + ")");
    check(vm.data_var(18) == -1, "vm: Rest wie in C");
    check(vm.data_var(19) == 1, "vm: Rückgabewert im Vergleich");
    check(vm.data_var(20) == 6, "vm: Zuweisungen = += -= |= &= ++ -- (" + std::to_string(vm.data_var(20)) + ")");
    check(vm.data_var(4) == 70, "vm: Zuweisung an Feldelement");
    check(vars.global(50) == 9 && vm.data_var(21) == 10, "vm: globale Spielvariable schreiben und lesen");
    check(vm.data_var(22) == 0 && vm.stats().bad_data == 1, "vm: Feldzugriff außerhalb liefert 0 und wird gezählt");
    check(api.strings.size() == 1 && api.strings[0] == "gno", "vm: Zeichenkette als Argument über die Adresse lesbar");
    check(vm.data_var(23) == int32_t(0x80000000u), "vm: Überlauf wie 32 Bit");
    check(vm.data_var(30) == ScriptVm::data_address(2) && vm.read_word(vm.data_var(30), 1) == 6,
          "vm: Datenzeiger (Verweis 0xc0) beim Laden auf Adressen umgerechnet");
    check(vm.read_string(vars.global(GameVars::kCurrentLevel)) == "test" &&
              vm.read_string(vars.global(GameVars::kCurrentScene)) == "raum",
          "vm: CURRENT_LEVEL und CURRENT_SCENE zeigen auf Gebiets- und Raumnamen");
    check(vm.describe(ScriptVm::data_address(5)) == "\"gno\"" && vm.describe(ScriptVm::data_address(2)) == "&2" &&
              vm.describe(-5) == "-5",
          "vm: describe für Protokolle");
}

SILVER_TEST(vm_control) {
    std::vector<int32_t> words(40, 0);
    std::vector<ScriptStmt> s0;
    s0.push_back(If(E({I(0)}), {Set(10, E({I(1)}))}));
    s0.push_back(Else({Set(10, E({I(2)}))}));  // 2
    s0.push_back(If(E({I(1)}), {Set(11, E({I(1)}))}));
    s0.push_back(CallS(3, {}));
    s0.push_back(Else({Set(11, E({I(5)}))}));                // Else nach Aufruf: gehört zum If, bleibt 1
    s0.push_back(While(E({V(12), Lt(), I(5)}), {Inc(12)}));  // 5
    s0.push_back(While(E({I(1)}), {Inc(13), If(E({V(13), Eq(), I(3)}), {St(ScriptStmtKind::Break)})}));  // 3
    // switch (5): case 5 ohne break fällt in case 6 durch; case 7 nicht.
    s0.push_back(Switch(E({V(12)}), {{5, 0}, {6, 1}, {7, 3}}, -1,
                        {Set(14, E({I(50)})), Set(15, E({I(60)})), St(ScriptStmtKind::Break), Set(16, E({I(70)}))}));
    s0.push_back(Switch(E({I(99)}), {{1, 0}}, 1, {Set(17, E({I(2)})), Set(17, E({I(1)}))}));  // Sonst: 1
    s0.push_back(Run(3));                                                                     // 18 = 1, return
    s0.push_back(While(E({I(1)}), {Inc(19)}));                                                // Grenze
    s0.push_back(Run(4));  // Rekursion bis zur Tiefengrenze
    s0.push_back(While(E({V(21), Lt(), I(3)}),
                       {Inc(21), Switch(E({V(21)}), {{2, 0}}, -1, {Set(22, E({I(1)})), St(ScriptStmtKind::Break)})}));
    s0.push_back(Run(9));  // unbekanntes Skript
    s0.push_back(St(ScriptStmtKind::Return));
    s0.push_back(Set(23, E({I(1)})));  // nicht erreicht
    std::vector<ScriptStmt> s3 = {Set(18, E({I(1)})), St(ScriptStmtKind::Return), Set(18, E({I(2)}))};
    std::vector<ScriptStmt> s4 = {Inc(20), Run(4)};
    ScriptFile f = make_file({s0, {}, {}, s3, s4}, words);
    TestApi api;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(f, "test/raum", "test");
    check(vm.enter() == ScriptVm::Status::Done, "vm: Kontrollfluss läuft durch");
    check(vm.data_var(10) == 2, "vm: if/else");
    check(vm.data_var(11) == 1 && vm.stats().else_without_if == 0,
          "vm: Else nach Zwischenanweisung gehört zum If davor");
    check(vm.data_var(12) == 5, "vm: while zählt bis 5");
    check(vm.data_var(13) == 3, "vm: break verlässt while");
    check(vm.data_var(14) == 50 && vm.data_var(15) == 60 && vm.data_var(16) == 0,
          "vm: switch springt auf den Fall, fällt ohne break durch, break beendet");
    check(vm.data_var(17) == 1, "vm: switch-Sonst-Fall");
    check(vm.data_var(18) == 1, "vm: Skriptaufruf mit return");
    check(vm.data_var(19) == int32_t(ScriptVm::kMaxWhileIterations) && vm.stats().while_limits == 1,
          "vm: while bricht nach " + num(ScriptVm::kMaxWhileIterations) + " Durchläufen ab (" +
              std::to_string(vm.data_var(19)) + ")");
    check(vm.data_var(20) == int32_t(ScriptVm::kMaxScriptDepth) - 1 && vm.stats().depth_limits == 1,
          "vm: Rekursion endet an der Tiefengrenze (" + std::to_string(vm.data_var(20)) + ")");
    check(vm.data_var(21) == 3 && vm.data_var(22) == 1, "vm: break im switch verlässt nur den switch");
    check(vm.stats().bad_script == 1, "vm: unbekanntes Skript wird gezählt");
    check(vm.data_var(23) == 0, "vm: return beendet Skript 0");
}

SILVER_TEST(vm_wait_and_vars) {
    std::vector<int32_t> words(20, 0);
    std::vector<ScriptStmt> s0 = {Set(10, E({I(1)})), CallS(37, {E({I(0)})}), Set(10, E({I(2)}))};
    std::vector<ScriptStmt> s1 = {Inc(11)};
    std::vector<ScriptStmt> s2 = {CallS(37, {E({I(0)})}), Assign(GvO(4, 9, 8), ScriptAssignOp::Increment),
                                  Set(12, E({Val(GvO(4, 9, 8))}))};
    ScriptFile f = make_file({s0, s1, s2}, words);
    TestApi api;
    api.wait_calls = 3;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(f, "gebiet/a", "gebiet");
    bool ok = vm.enter() == ScriptVm::Status::Waiting && vm.data_var(10) == 1;
    ok = ok && vm.tick() == ScriptVm::Status::Waiting && vm.data_var(10) == 1;
    ok = ok && vm.tick() == ScriptVm::Status::Done && vm.data_var(10) == 2 && vm.data_var(11) == 0;
    ok = ok && vm.tick() == ScriptVm::Status::Done && vm.data_var(11) == 1;
    check(ok && api.count(37) == 3 && vm.stats().waits == 2,
          "vm: Aufruf mit request_wait hält Skript 0 an und wiederholt ihn im nächsten Takt, danach läuft Skript 1");
    check(vars.global(GameVars::kScriptTime) == 3, "vm: script_time zählt die Takte");
    api.calls_37 = 0;
    check(vm.leave() == ScriptVm::Status::Done && api.count(37) == 4 && vars.scene_field("gebiet/a", 8) == 1 &&
              vars.global(GameVars::kScriptTime) == 0,
          "vm: Skript 2 läuft ohne Warten, room_state im Raum gespeichert, script_time zurückgesetzt");
    vm.load(f, "gebiet/b", "gebiet");
    vm.leave();
    check(vm.data_var(12) == 1 && vars.scene_field("gebiet/b", 8) == 1, "vm: anderer Raum hat eigenen room_state");
    vm.load(f, "gebiet/a", "gebiet");
    check(vm.data_var(10) == 0, "vm: Datenvariablen frisch je Laden");
    vm.leave();
    check(vm.data_var(12) == 2, "vm: room_state bleibt über Raumwechsel erhalten");
    // Objektfelder (Art 4) hängen an script_object.
    std::vector<ScriptStmt> c0 = {Assign(GvO(2, 0, GameVars::kScriptObject), ScriptAssignOp::Set, E({I(7)})),
                                  Assign(GvO(4, 3, 28), ScriptAssignOp::Set, E({I(100)})),
                                  Assign(GvO(2, 0, GameVars::kScriptObject), ScriptAssignOp::Set, E({I(8)})),
                                  Assign(GvO(4, 3, 28), ScriptAssignOp::Set, E({I(55)}))};
    ScriptFile cf = make_file({c0}, words);
    vm.load(cf, "chars/test", "chars");
    vm.run(0);
    check(vars.object_field(7, 3, 28) == 100 && vars.object_field(8, 3, 28) == 55,
          "vm: Spielvariable *character_stats_p+7 (HP) je script_object");
    check(game_var_label(4, 3, 28) == "HP" && game_var_label(4, 9, 8) == "room_state" &&
              game_var_label(2, 0, 91) == "script_time" && game_var_label(4, 3, 108) == "*character_stats_p+27" &&
              game_var_label(4, 2, 16) == "unknown_04_02_10",
          "vm: Namen der Spielvariablen wie in silver-sct");
    bool names = true;
    for (uint32_t b = 0; b + 1 < GameVars::kGlobalCount; ++b) names = names && global_var_name(b) != nullptr;
    check(names && std::string(global_var_name(100)) == "changed_scene_via_map" &&
              std::string(global_var_name(37)) == "script_object" && global_var_name(101) == nullptr &&
              game_var_label(2, 0, 101) == "unknown_02_00_65",
          "vm: 101 globale Namen (b = Katalognummer - 1), b = 101 unbenannt");
}

// Alle Aufrufe in allen Dateien gegen die Tabelle: Argumentzahl, Rückgabe, Katalogabweichungen, Spielvariablen.
SILVER_TEST_DATA(vm_function_table) {
    std::set<std::string> names;
    size_t named = 0, unknown = 0;
    bool ok_names = true;
    for (uint32_t n = 0; n < kFunctionCount; ++n) {
        const FunctionInfo* fi = function_info(n);
        ok_names = ok_names && fi && fi->number == n && names.insert(fi->name).second;
        if (!fi) continue;  // meldet die Prüfung unten statt abzustürzen
        if (fi->source == FunctionSource::Katalog) ++named;
        if (fi->source == FunctionSource::Unbekannt) ++unknown;
        if (fi->source != FunctionSource::Katalog) ok_names = ok_names && fi->name == "fn_" + std::to_string(n);
    }
    check(ok_names && function_info(kFunctionCount) == nullptr, "Funktionstabelle: 313 Einträge, Namen eindeutig");
    check(named == 94 && unknown == 32,
          "Funktionstabelle: 94 benannt (Katalog), 32 nie aufgerufen (" + num(named) + ", " + num(unknown) + ")");
    check(find_function("char_walk_to") && find_function("char_walk_to")->number == 24 && find_function("fn_80") &&
              find_function("fn_80")->number == 80,
          "Funktionstabelle: Suche nach Namen");

    GameData data(game_dir);
    struct Walk {
        std::map<uint32_t, std::map<size_t, size_t>> argc;
        std::map<uint32_t, size_t> as_value;
        std::map<std::string, size_t> bad_vars;
        size_t whiles = 0, while_with_call = 0;
        static bool has_call(const ScriptExpr& e) {
            for (const ScriptExprItem& it : e.items) {
                if (it.kind == ScriptItemKind::Operand && it.operand.kind == ScriptOperandKind::Call) return true;
                if (it.kind == ScriptItemKind::Operand)
                    for (const ScriptExpr& a : it.operand.args)
                        if (has_call(a)) return true;
                for (const ScriptExpr& r : it.rhs)
                    if (has_call(r)) return true;
            }
            return false;
        }
        void expr(const ScriptExpr& e) {
            for (const ScriptExprItem& it : e.items) {
                if (it.kind == ScriptItemKind::Operand) operand(it.operand, true);
                for (const ScriptExpr& r : it.rhs) expr(r);
            }
        }
        void operand(const ScriptOperand& o, bool value) {
            if (o.kind == ScriptOperandKind::Call) {
                ++argc[o.value][o.args.size()];
                if (value) ++as_value[o.value];
            }
            if (o.kind == ScriptOperandKind::GameVar) {
                bool ok = o.value == 2 ? o.a == 0 && o.b < GameVars::kGlobalCount
                                       : o.value == 4 && (object_pointer_name(o.a) || o.a == 2) && o.b % 4 == 0;
                if (!ok) ++bad_vars[game_var_label(o.value, o.a, o.b)];
            }
            for (const ScriptExpr& a : o.args) expr(a);
        }
        void stmts(const std::vector<ScriptStmt>& body) {
            for (const ScriptStmt& s : body) {
                if (s.kind == ScriptStmtKind::Call) operand(s.target, false);
                if (s.kind == ScriptStmtKind::Assign) operand(s.target, true);
                if (s.kind == ScriptStmtKind::While) {
                    ++whiles;
                    if (has_call(s.expr)) ++while_with_call;
                }
                if (!s.expr.items.empty()) expr(s.expr);
                stmts(s.body);
            }
        }
    } w;
    for (const std::string& path : data.find("sct")) {
        std::vector<uint8_t> bytes = read_file(path);
        ScriptFile f = parse_script(view(bytes));
        for (const Script& s : f.scripts)
            if (s.parent < 0) w.stmts(s.body);
    }
    size_t calls = 0, bad_argc = 0, bad_ret = 0;
    std::set<uint32_t> catalog_diff;
    for (auto& [fn, m] : w.argc) {
        const FunctionInfo* fi = function_info(fn);
        for (auto& [n, c] : m) {
            calls += c;
            if (!fi || fi->args != int(n)) {
                bad_argc += c;
                std::printf("     Funktion %u: %zu Aufrufe mit %zu Argumenten\n", fn, c, n);
            }
        }
        if (fi && w.as_value.count(fn) && !fi->returns) ++bad_ret;
    }
    for (uint32_t n = 0; n < kFunctionCount; ++n) {
        const FunctionInfo* fi = function_info(n);
        if (fi->catalog_args >= 0 && fi->catalog_args != fi->args) catalog_diff.insert(n);
        if ((fi->args >= 0) != (w.argc.count(n) != 0)) ++bad_ret;
    }
    check(w.argc.size() == 281, "Funktionen: " + num(w.argc.size()) + " verschiedene in den Dateien (erwartet 281)");
    check(bad_argc == 0, "Funktionen: Argumentzahl stimmt bei allen " + num(calls) + " Aufrufen mit der Tabelle");
    check(bad_ret == 0, "Funktionen: Rückgabe genutzt und 'nie aufgerufen' passen zur Tabelle");
    // Katalog (silver-sct functions.md, Spalte N.o Arguments) weicht ab bei 35 char_approach_char_pos (Katalog 2, die
    // Parameterliste dort nennt aber 3), 79 set_char_init_state (1 statt 2) und 304 char_unfollow_char (2 statt 1).
    check(catalog_diff == std::set<uint32_t>{35, 79, 304},
          "Funktionen: Katalog-Argumentzahl weicht nur bei 35, 79, 304 von den Dateien ab (" +
              num(catalog_diff.size()) + ")");
    // Warten: keine while-Bedingung ruft eine Funktion (Schleifen laufen über Figurenlisten, Zähler, Datenfelder);
    // is_char_standing (37) steht nur in Bedingungen, nie als Anweisung. Die Skripte warten also über Zustände,
    // die Skript 1 in jedem Takt prüft, nicht durch blockierende Aufrufe.
    check(w.while_with_call == 0, "Warten: keine der " + num(w.whiles) + " while-Bedingungen enthält einen Aufruf");
    check(w.as_value[37] == w.argc[37][1] && w.argc[37][1] > 300,
          "Warten: is_char_standing nur als Wert (" + num(w.as_value[37]) + " Aufrufe)");
    for (auto& [k, c] : w.bad_vars) std::printf("     unbekannte Spielvariable %s (%zu)\n", k.c_str(), c);
    check(w.bad_vars.empty(), "Spielvariablen: alle Nummern und Zeiger bekannt");
}

// 211 wie die Exe: die Obergrenze kommt nie vor (0x4da200); gleiche Grenzen geben die Grenze.
SILVER_TEST(vm_randomize_int_excludes_upper) {
    NullApi api;
    std::set<int32_t> seen;
    for (int i = 0; i < 400; ++i) seen.insert(api.randomize_int(0, 6));
    check(seen == std::set<int32_t>{0, 1, 2, 3, 4, 5}, "randomize_int(0, 6) gibt 0 bis 5");
    check(api.randomize_int(3, 3) == 3, "randomize_int(3, 3) gibt 3");
}

// boilarea.sct gegen out/boilarea.tsct (silver-sct): Aufrufe in on_load, Raumzustand 4, on_exit.
SILVER_TEST_DATA(vm_boilarea) {
    GameData data(game_dir);
    std::vector<uint8_t> bytes = read_file(data.path("levels/gno/boilarea/boilarea.sct"));
    ScriptFile f = parse_script(view(bytes));
    NullApi api;
    api.set_log_limit(1000);
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(f, "gno/boilarea", "gno");
    vm.enter();
    // on_load: func_124(); load_sound_set(64); play_loaded_sound(1, -1, 64, 0); load_sound_set(39); dann
    // is_room_cleared = 0, room_state = 0: case 0, nichts weiter.
    const auto& log = api.log();
    bool ok = log.size() == 4 && log[0].function == 292 && log[1].function == 189 &&
              log[1].args == std::vector<int32_t>{64} && log[2].function == 162 &&
              log[2].args == std::vector<int32_t>{1, -1, 64, 0} && log[3].function == 189 &&
              log[3].args == std::vector<int32_t>{39};
    check(ok, "boilarea: on_load ruft 292, 189(64), 162(1, -1, 64, 0), 189(39) (" + num(log.size()) + " Aufrufe)");
    // Raumzustand 4: if(!func_c0(101, "gno", "boilintr")) put_item_in_position(&VAR_1, 57, 0, 0)
    api.clear();
    api.set_log_limit(1000);
    vars.set_scene_field("gno/boilarea", GameVars::kRoomState, 4);
    vm.load(f, "gno/boilarea", "gno");
    std::string a1, a2;
    int32_t pos_x = 0;
    vm.set_trace([&](const ScriptVm::CallTrace& t) {
        if (t.function == 192 && t.argc == 3) {
            a1 = vm.read_string(t.args[1]);
            a2 = vm.read_string(t.args[2]);
        }
        if (t.function == 154 && t.argc == 4) pos_x = vm.read_word(t.args[0], 0);
    });
    vm.enter();
    ok = api.log().size() == 6 && api.log()[4].function == 192 && api.log()[5].function == 154 && a1 == "gno" &&
         a2 == "boilintr" && pos_x == -1810 && api.log()[5].args[1] == 57;
    check(ok,
          "boilarea: Zustand 4 fragt func_c0(101, \"gno\", \"boilintr\") und legt Gegenstand 57 bei VAR_1 "
          "(-1810, ...) ab");
    vm.leave();
    check(vars.scene_field("gno/boilarea", GameVars::kRoomState) == 5,
          "boilarea: on_exit zählt room_state von 4 auf 5");
}

// albert.sct (silver-sct out/albert.tsct): on_load setzt Werte der Figur in script_object, Skript 1 setzt
// override_movement_anims_table auf &VAR_5, dessen erstes Wort auf VAR_0 zeigt, dessen erstes auf "cough".
SILVER_TEST_DATA(vm_albert) {
    GameData data(game_dir);
    std::vector<uint8_t> bytes = read_file(data.path("chars/albert/albert.sct"));
    ScriptFile f = parse_script(view(bytes));
    NullApi api;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(f, "chars/albert", "chars");
    vars.set_global(GameVars::kScriptObject, 77);
    vm.enter();
    check(vars.object_field(77, 3, 8) == 48 && vars.object_field(77, 3, 28) == 30 && vars.object_field(77, 3, 44) == 42,
          "albert: STRENGTH 48, HP 30, ARMOUR_CLASS 42 an script_object");
    vm.tick();
    int32_t table = vars.global(17);
    check(vm.read_string(vm.read_word(vm.read_word(table, 0), 0)) == "cough",
          "albert: override_movement_anims_table -> VAR_5 -> VAR_0 -> \"cough\" (Zeiger umgerechnet)");
}

// Alle 461 Dateien: Skript 0, 200 Takte Skript 1, Skript 2 gegen die NullApi.
SILVER_TEST_DATA(vm_all_scripts) {
    GameData data(game_dir);
    std::vector<std::string> files = data.find("sct");
    auto t0 = std::chrono::steady_clock::now();
    size_t bad = 0;
    ScriptVm::Stats total;
    std::map<uint32_t, uint64_t> calls;
    std::map<std::string, uint64_t> while_files, data_files;
    uint64_t argc_mismatch = 0;
    for (const std::string& path : files) {
        try {
            std::vector<uint8_t> bytes = read_file(path);
            ScriptFile f = parse_script(view(bytes));
            NullApi api;
            GameVars vars;
            ScriptVm vm(api, vars);
            auto room = room_of(path);
            vm.load(f, room.first, room.second);
            vm.enter();
            for (int i = 0; i < 200; ++i) vm.tick();
            vm.leave();
            const ScriptVm::Stats& s = vm.stats();
            total.runs += s.runs;
            total.statements += s.statements;
            total.calls += s.calls;
            total.while_limits += s.while_limits;
            total.aborted += s.aborted;
            total.depth_limits += s.depth_limits;
            total.bad_script += s.bad_script;
            total.bad_data += s.bad_data;
            total.div_zero += s.div_zero;
            total.stray_break += s.stray_break;
            total.else_without_if += s.else_without_if;
            total.bad_game_var += s.bad_game_var;
            total.waits += s.waits;
            if (s.while_limits) while_files[room.first] += s.while_limits;
            if (s.bad_data) data_files[room.first] += s.bad_data;
            for (auto& [fn, m] : s.argc_per_function)
                for (auto& [n, c] : m) {
                    calls[fn] += c;
                    const FunctionInfo* fi = function_info(fn);
                    if (!fi || fi->args != int(n)) argc_mismatch += c;
                }
        } catch (const std::exception& e) {
            if (++bad <= 10) std::printf("     %s: %s\n", path.c_str(), e.what());
        }
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    check(files.size() == 461 && bad == 0,
          "vm: alle " + num(files.size()) + " Dateien ohne Ausnahme (" + num(bad) + ")");
    check(total.aborted == 0, "vm: kein Lauf über " + num(ScriptVm::kMaxSteps) + " Anweisungen (Endlosschleife)");
    check(total.depth_limits == 0 && total.bad_script == 0, "vm: Skriptaufrufe alle gültig, keine Rekursion");
    check(total.bad_game_var == 0 && total.stray_break == 0, "vm: Spielvariablen bekannt, kein break außerhalb");
    check(argc_mismatch == 0, "vm: Argumentzahl stimmt bei allen ausgeführten Aufrufen");
    check(total.waits == 0, "vm: NullApi wartet nie");
    std::printf("     %s Läufe, %s Anweisungen, %s Aufrufe von %zu Funktionen, %.1f s\n", num(total.runs).c_str(),
                num(total.statements).c_str(), num(total.calls).c_str(), calls.size(), secs);
    std::printf("     while-Grenze %s, Datenzugriff außerhalb %s, Division durch 0 %s, Else ohne If %s\n",
                num(total.while_limits).c_str(), num(total.bad_data).c_str(), num(total.div_zero).c_str(),
                num(total.else_without_if).c_str());
    for (auto& [r, c] : while_files) std::printf("       while-Grenze in %s: %s\n", r.c_str(), num(c).c_str());
    for (auto& [r, c] : data_files) std::printf("       außerhalb der Daten in %s: %s\n", r.c_str(), num(c).c_str());
    // Häufigste Funktionen im Lauf.
    std::vector<std::pair<uint64_t, uint32_t>> top;
    top.reserve(calls.size());
    for (auto& [fn, c] : calls) top.emplace_back(c, fn);
    std::sort(top.rbegin(), top.rend());
    std::string line;
    for (size_t i = 0; i < top.size() && i < 8; ++i)
        line += std::string(i ? ", " : "") + function_info(top[i].second)->name + " " + num(top[i].first);
    std::printf("     häufigste: %s\n", line.c_str());
}
