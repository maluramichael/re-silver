// Die Schnittstelle für Mod-Autoren (docs/modding.md) ist festgehalten: Ereignisse, Lua-Funktionen, mod.ini-Schlüssel,
// load_order.txt, Überlagerungsregeln und die Versionen, die das Dokument nennt, müssen mit dem Quelltext und der
// Engine übereinstimmen. Ändert jemand einen Namen im Code oder im Dokument, wird der Lauf rot; eine Probe im selben
// Fall zeigt, dass der Vergleich eine Namensänderung auch findet (Vorbild: re-stta tests/test_mod_interface.py). Nach
// docs/modding.md: nur rückwärtskompatibel erweitern, ein Bruch braucht einen Versionssprung.
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "mods/mod_api.h"
#include "mods/mod_scripts.h"
#include "mods/mod_set.h"
#include "mods_fixture.h"

using namespace silver;
using namespace silver::mods;
using silver::test::check;

namespace {

std::string source(const std::string& rel) {
    return silver::test::read_text(std::string(SILVER_SOURCE_DIR) + "/" + rel);
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
        start = end + 1;
    }
    return out;
}

// Die erste Zelle jeder Tabellenzeile unter "## <heading>" (bis zur nächsten Überschrift der Ebene 2), ohne die
// Backticks: "| `on_tick` | ..." gibt "on_tick".
std::set<std::string> first_cells(const std::string& doc, const std::string& heading) {
    std::set<std::string> out;
    bool inside = false;
    for (const std::string& line : split_lines(doc)) {
        if (line.rfind("## ", 0) == 0) inside = line == "## " + heading;
        if (!inside || line.rfind("| `", 0) != 0) continue;
        const size_t end = line.find('`', 3);
        if (end != std::string::npos) out.insert(line.substr(3, end - 3));
    }
    return out;
}

std::set<std::string> without_call(const std::set<std::string>& names) {
    std::set<std::string> out;
    for (const std::string& n : names) out.insert(n.substr(0, n.find('(')));
    return out;
}

// Was im Dokument steht und nicht im Code ("doc:name") und umgekehrt ("code:name").
std::vector<std::string> differences(const std::set<std::string>& doc, const std::set<std::string>& code) {
    std::vector<std::string> out;
    for (const std::string& n : doc)
        if (!code.count(n)) out.push_back("doc:" + n);
    for (const std::string& n : code)
        if (!doc.count(n)) out.push_back("code:" + n);
    return out;
}

std::string show(const std::vector<std::string>& v) {
    std::string out;
    for (const std::string& s : v) out += s + " ";
    return out;
}

std::set<std::string> engine_events() {
    return std::set<std::string>(kModEvents, kModEvents + kModEventCount);
}

std::set<std::string> engine_functions() {
    std::set<std::string> out;
    for (const ApiFunction& f : api_functions()) out.insert(std::string(f.table) + "." + f.name);
    return out;
}

// Das Feld von ModInfo, in das der Schlüssel der mod.ini gelesen wird.
const std::string& ini_field(const ModInfo& info, const std::string& key) {
    if (key == "name") return info.name;
    if (key == "version") return info.version;
    if (key == "author") return info.author;
    if (key == "description") return info.description;
    if (key == "min_engine") return info.min_engine;
    return key == "script" ? info.script : info.api;
}

std::string replace_all(std::string text, const std::string& from, const std::string& to) {
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

}  // namespace

SILVER_TEST(mods_interface_events) {
    const std::string doc = source("docs/modding.md");
    const std::vector<std::string> diff = differences(first_cells(doc, "Events"), engine_events());
    check(diff.empty(), "Ereignisse in docs/modding.md und kModEvents stimmen überein: " + show(diff));
    const std::string impl = source("engine/mods/mod_scripts.cpp");
    for (const std::string& e : engine_events())
        check(impl.find("emit(\"" + e + "\"") != std::string::npos, "der Quelltext löst " + e + " tatsächlich aus");
    // Probe: ein umbenanntes Ereignis im Dokument oder im Code fällt auf.
    check(!differences(first_cells(replace_all(doc, "`on_tick`", "`on_tock`"), "Events"), engine_events()).empty(),
          "Probe: umbenanntes Ereignis wird gefunden");
    std::set<std::string> renamed = engine_events();
    renamed.erase("on_key"), renamed.insert("on_keys");
    check(!differences(first_cells(doc, "Events"), renamed).empty(),
          "Probe: umbenanntes Ereignis im Code wird gefunden");
}

SILVER_TEST(mods_interface_api_functions) {
    const std::string doc = source("docs/modding.md");
    const std::vector<std::string> diff = differences(without_call(first_cells(doc, "Lua API")), engine_functions());
    check(diff.empty(), "Funktionen in docs/modding.md und api_functions() stimmen überein: " + show(diff));
    check(!differences(without_call(first_cells(replace_all(doc, "`hero.heal(", "`hero.mend("), "Lua API")),
                       engine_functions())
               .empty(),
          "Probe: umbenannte Funktion wird gefunden");
    // Dazu die Funktionen des Hosts, die jeder Mod hat.
    for (const char* n : {"engine.register_handler", "engine.random", "engine.log", "engine.api"})
        check(doc.find(n) != std::string::npos, std::string("docs/modding.md nennt ") + n);
}

SILVER_TEST(mods_interface_ini_keys) {
    const std::string doc = source("docs/modding.md");
    const std::set<std::string> keys = first_cells(doc, "mod.ini");
    const std::set<std::string> expected = {"name", "version", "author", "description", "min_engine", "script", "api"};
    check(differences(keys, expected).empty(), "mod.ini-Schlüssel im Dokument: " + show(differences(keys, expected)));
    // Jeder dokumentierte Schlüssel wird von der Engine wirklich gelesen.
    const silver::test::TempDir tmp("iface_ini");
    for (const std::string& key : keys) {
        silver::test::write_mod(tmp.sub("mods"), "m", "[mod]\n" + key + " = 1.5\n");
        const ModInfo info = read_mod_info(tmp.sub("mods"), "m");
        check(ini_field(info, key) == "1.5", "mod.ini: " + key + " wird gelesen");
    }
    check(!differences(first_cells(replace_all(doc, "`min_engine`", "`minimum_engine`"), "mod.ini"), expected).empty(),
          "Probe: umbenannter Schlüssel wird gefunden");
}

SILVER_TEST(mods_interface_files_order_and_versions) {
    const std::string doc = source("docs/modding.md");
    for (const std::string& n : {std::string("mods/") + kLoadOrderFile, std::string(kModIniFile),
                                 std::string("silver/"), std::string("fixed.pal"), std::string("options.pal"),
                                 std::string("# <folder>"), std::string("silver.log"), std::string("original mode")})
        check(doc.find(n) != std::string::npos, "docs/modding.md nennt " + n);
    check(doc.find(std::string("Lua API version: ") + kLuaApiVersion + "\n") != std::string::npos ||
              doc.find(std::string("Lua API version: ") + kLuaApiVersion + "\r") != std::string::npos,
          "docs/modding.md nennt die Version der Lua-Schnittstelle (" + std::string(kLuaApiVersion) + ")");
    check(doc.find(std::string("Engine version: ") + kEngineVersion) != std::string::npos,
          "docs/modding.md nennt die Engine-Version (" + std::string(kEngineVersion) + ")");
    // Die Syntax, die das Dokument beschreibt, ist die der Engine.
    const std::vector<LoadLine> lines = parse_load_order("first\n# second\n");
    check(lines.size() == 2 && lines[0].enabled && lines[0].folder == "first" && !lines[1].enabled &&
              lines[1].folder == "second",
          "load_order.txt: eine Zeile je Ordner, '# <ordner>' ist aus");
    const silver::test::TempDir tmp("iface_order");
    silver::test::write_mod(tmp.sub("mods"), "a", "", {{"silver/levels/x.txt", "A"}});
    silver::test::write_mod(tmp.sub("mods"), "b", "", {{"silver/levels/x.txt", "B"}});
    silver::test::write_text(tmp.sub("mods/") + kLoadOrderFile, "b\na\n");
    const auto set = ModSet::load(tmp.sub("mods"), LoadMode::Normal);
    check(silver::test::read_text(set->overlay().at("silver/levels/x.txt")) == "B" && set->conflicts().size() == 1,
          "die oberste Zeile gewinnt, der Konflikt wird gemeldet");
    check(std::string(kLoadOrderFile) == "load_order.txt" && std::string(kModIniFile) == "mod.ini", "Dateinamen");
}

// Das Beispiel aus docs/examples läuft wirklich: Hinweis beim Betreten eines Raums, Lebenspunkte nach einem Sieg, F4.
namespace {

class ExampleState : public ModState {
public:
    int64_t tick() const override { return now; }
    std::string room() const override { return "gno/boilarea"; }
    int var(int) const override { return 0; }
    bool set_var(int, int) override { return false; }
    int party_size() const override { return 2; }
    std::string hero_id(int i) const override { return i == 1 ? "hdavid" : i == 2 ? "hbeth" : ""; }
    int hero_hp(int i) const override { return i == 1 || i == 2 ? hp[i - 1] : -1; }
    int hero_max_hp(int i) const override { return i == 1 || i == 2 ? 100 : -1; }
    int heal_hero(int i, int amount) override {
        if (i < 1 || i > 2) return 0;
        const int before = hp[i - 1];
        hp[i - 1] = before + amount > 100 ? 100 : before + amount;
        return hp[i - 1] - before;
    }
    int hurt_hero(int, int) override { return 0; }
    int gold() const override { return 0; }
    int add_gold(int) override { return 0; }
    int64_t now = 10;
    int hp[2] = {50, 98};
};

}  // namespace

SILVER_TEST(mods_interface_example_mod_runs) {
    const std::string dir = std::string(SILVER_SOURCE_DIR) + "/docs/examples";
    const auto set = ModSet::build(dir, {{"room-hint", true}});
    check(set->mods().size() == 1 && set->mods()[0].script_ok, "docs/examples/room-hint ist ein ladbarer Mod");
    if (set->mods().size() != 1) return;
    ExampleState st;
    ModScripts ms(*set, st, 1, {"F4"});
    check(ms.running() == 1 && ms.messages().empty(), "das Skript lädt ohne Fehler");
    ms.begin_step();
    ms.game_start();
    ms.room_enter("gno/boilarea");
    ms.tick(10);
    check(ms.texts().size() == 1 && ms.texts()[0].text.find("gno/boilarea") != std::string::npos,
          "Hinweistext beim Betreten eines Raums");
    st.now = 10 + 200;
    ms.begin_step();
    ms.tick(st.now);
    check(ms.texts().empty(), "nach ein paar Sekunden verschwindet der Hinweis");
    ms.enemy_killed("fsgrunt");
    check(st.hp[0] == 55 && st.hp[1] == 100, "Lebenspunkte nach einem Sieg: alle Helden, höchstens bis zum Maximum");
    ms.key("F4");
    st.now = 400;
    ms.begin_step();
    ms.room_enter("gno/screen6");
    ms.tick(405);
    check(ms.texts().empty(), "F4 schaltet den Hinweis aus");
    ms.key("F4");
    ms.room_enter("gno/screen6");
    ms.tick(405);
    check(ms.texts().size() == 1, "und wieder ein");
}

// mods/ gehört dem Spieler: das Setup löscht nur, was es selbst anlegt (feste Dateinamen), und entfernt den
// Installationsordner nur, wenn er leer ist. Geprüft am Quelltext von setup/setup.cpp und setup/self_delete.cpp (das
// Setup selbst lässt sich hier nicht ausführen); docs/installer.md beschreibt dasselbe.
SILVER_TEST(mods_setup_keeps_the_mods_folder) {
    const std::string setup = source("setup/setup.cpp");
    const size_t from = setup.find("bool uninstall(");
    const size_t to = setup.find("std::wstring status_text(", from);
    check(from != std::string::npos && to != std::string::npos && to > from, "die Funktion uninstall ist zu finden");
    if (from == std::string::npos || to == std::string::npos || to < from) return;
    const std::string body = setup.substr(from, to - from);
    for (const char* forbidden : {"mods", "SHFileOperation", "FindFirstFile", "FindNextFile", "\\*"})
        check(body.find(forbidden) == std::string::npos, std::string("uninstall enthält kein '") + forbidden + "'");
    check(body.find("RemoveDirectoryW(dir.c_str())") != std::string::npos, "der Ordner wird nur leer entfernt");
    const std::string self = source("setup/self_delete.cpp");
    check(self.find("rd \\\"") != std::string::npos && self.find("rd /s") == std::string::npos &&
              self.find("rmdir") == std::string::npos,
          "auch die Selbstlöschung entfernt den Ordner nur, wenn er leer ist (rd ohne /s)");
}
