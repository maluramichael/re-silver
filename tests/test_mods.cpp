// Datenmods (engine/mods/mod_set.*, assets/game_data.*, docs/modding.md): Überlagerung von Spieldateien, Reihenfolge,
// "# <ordner>" als aus, Konflikte, Original-Modus, mod.ini, Ordner für den Launcher. Alles mit kleinen Wegwerf-Ordnern,
// ohne Spieldaten.
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "mods/mod_set.h"
#include "mods_fixture.h"

using namespace silver;
using namespace silver::mods;
using silver::test::check;
using silver::test::TempDir;
using silver::test::tree_snapshot;
using silver::test::write_mod;
using silver::test::write_text;

namespace {

// Ein Spielordner mit zwei Dateien unter silver/ und der Palette, daneben ein Mod-Ordner.
struct World {
    explicit World(const std::string& name) : tmp(name) {
        write_text(tmp.sub("game/fixed.pal"), "orig-pal");
        write_text(tmp.sub("game/silver/levels/a.txt"), "orig-a");
        write_text(tmp.sub("game/silver/levels/b.txt"), "orig-b");
        mods = tmp.sub("mods");
    }
    GameData data(const ModSet& set) const {
        GameData d(tmp.sub("game"));
        d.set_overlay(set.overlay());
        return d;
    }
    TempDir tmp;
    std::string mods;
};

std::string read(const GameData& d, const std::string& rel) {
    return silver::test::read_text(d.path(rel));
}

}  // namespace

SILVER_TEST(mods_overlay_priority) {
    const World w("overlay");
    write_mod(w.mods, "modA", "[mod]\nname = Mod A\n",
              {{"silver/levels/a.txt", "A-a"}, {"silver/levels/c.txt", "A-c"}});
    write_mod(w.mods, "modB", "[mod]\nname = Mod B\n",
              {{"silver/levels/a.txt", "B-a"}, {"silver/levels/b.txt", "B-b"}, {"fixed.pal", "B-pal"}});
    const std::string before = tree_snapshot(w.tmp.sub("game"));

    // Ohne Overlay ändert sich nichts: derselbe Pfad wie immer.
    const GameData plain(w.tmp.sub("game"));
    check(plain.path("levels/a.txt") == path_join(path_join(plain.root(), "silver"), "levels/a.txt"),
          "ohne Mods: Pfad wie vorher");
    check(read(plain, "levels/a.txt") == "orig-a", "ohne Mods: Datei des Spiels");

    write_text(path_join(w.mods, "load_order.txt"), "modA\nmodB\n");
    const std::shared_ptr<const ModSet> set = ModSet::load(w.mods, LoadMode::Normal);
    check(set->mods().size() == 2 && set->mods()[0].name == "Mod A", "zwei Mods, A zuerst");
    const GameData d = w.data(*set);
    check(read(d, "levels/a.txt") == "A-a", "oberste Zeile gewinnt gegen das Spiel und gegen B");
    check(read(d, "levels/b.txt") == "B-b", "B ersetzt b.txt, das nur B liefert");
    check(read(d, "levels/c.txt") == "A-c", "A liefert eine Datei, die das Spiel nicht hat");
    check(d.path("levels/zzz.txt") == plain.path("levels/zzz.txt"), "was kein Mod liefert, kommt aus dem Spiel");
    check(silver::test::read_text(d.fixed_palette()) == "B-pal",
          "fixed.pal im Wurzelordner des Mods ersetzt die Palette");

    write_text(path_join(w.mods, "load_order.txt"), "modB\nmodA\n");
    const GameData d2 = w.data(*ModSet::load(w.mods, LoadMode::Normal));
    check(read(d2, "levels/a.txt") == "B-a", "Reihenfolge getauscht: B gewinnt");

    write_text(path_join(w.mods, "load_order.txt"), "modA\n# modB\n");
    const std::shared_ptr<const ModSet> only_a = ModSet::load(w.mods, LoadMode::Normal);
    const GameData d3 = w.data(*only_a);
    check(only_a->mods().size() == 1 && read(d3, "levels/b.txt") == "orig-b",
          "# <ordner> ist aus: b.txt wieder original");
    check(silver::test::read_text(d3.fixed_palette()) == "orig-pal", "ausgeschalteter Mod liefert die Palette nicht");

    check(tree_snapshot(w.tmp.sub("game")) == before, "der Spielordner bleibt Byte für Byte unverändert");
}

SILVER_TEST(mods_overlay_rooms_and_case) {
    const World w("rooms");
    // Ein Mod liefert ein ganzes Raumarchiv und schreibt die Pfade groß (Windows ist es egal, das Overlay auch).
    write_mod(w.mods, "newroom", "", {{"Silver/Levels/Gno/Boilarea/Boilarea.PAK", "mod-pak"}});
    write_text(path_join(w.mods, "load_order.txt"), "newroom\n");
    const GameData d = w.data(*ModSet::load(w.mods, LoadMode::Normal));
    check(silver::test::read_text(d.room_pak("gno/boilarea")) == "mod-pak", "room_pak findet das Archiv aus dem Mod");
    check(d.room_pak("gno/other") == d.path("levels/gno/other/other.pak"), "andere Räume wie bisher");
    check(d.overlay().count("silver/levels/gno/boilarea/boilarea.pak") == 1, "Schlüssel klein und mit '/'");
}

SILVER_TEST(mods_conflicts) {
    const World w("conflicts");
    write_mod(w.mods, "one", "[mod]\nname = One\n", {{"silver/levels/a.txt", "1"}, {"silver/levels/x.txt", "1x"}});
    write_mod(w.mods, "two", "[mod]\nname = Two\n", {{"silver/levels/A.txt", "2"}, {"silver/levels/y.txt", "2y"}});
    write_mod(w.mods, "three", "[mod]\nname = Three\n", {{"silver/levels/a.txt", "3"}});
    write_text(path_join(w.mods, "load_order.txt"), "one\ntwo\nthree\n");
    const std::shared_ptr<const ModSet> set = ModSet::load(w.mods, LoadMode::Normal);
    check(set->conflicts().size() == 2, "zwei Mods gegen den obersten: zwei Konflikte");
    check(set->conflicts()[0].file == "silver/levels/a.txt" && set->conflicts()[0].winner == "One" &&
              set->conflicts()[0].loser == "Two",
          "Konflikt: Datei, Gewinner, Verlierer (Groß-/Kleinschreibung zählt nicht)");
    check(set->conflicts()[1].loser == "Three", "auch der dritte Mod wird gemeldet");
    check(set->overlay().size() == 3, "Dateien nur eines Mods sind kein Konflikt (a, x, y)");
    check(set->describe() == "3 mods: 3 files, 2 conflicts", "Zeile fürs Log: " + set->describe());
    // Ohne den obersten Mod gibt es nur den Konflikt von two und three.
    const std::shared_ptr<const ModSet> two = ModSet::build(w.mods, {{"two", true}, {"three", true}});
    check(two->conflicts().size() == 1 && two->conflicts()[0].winner == "Two", "build prüft eine Auswahl ohne Datei");
    check(ModSet::build(w.mods, {{"one", true}, {"two", false}})->conflicts().empty(), "ausgeschaltet: kein Konflikt");
}

SILVER_TEST(mods_original_mode_loads_nothing) {
    const World w("original");
    write_mod(w.mods, "m", "[mod]\nname = M\nscript = main.lua\napi = 1\n",
              {{"silver/levels/a.txt", "M"}, {"main.lua", "engine.log('x')"}});
    write_text(path_join(w.mods, "load_order.txt"), "m\n");
    const std::shared_ptr<const ModSet> normal = ModSet::load(w.mods, LoadMode::Normal);
    check(normal->mods().size() == 1 && normal->overlay().size() == 1, "normal: der Mod ist aktiv");
    const std::shared_ptr<const ModSet> original = ModSet::load(w.mods, LoadMode::Original);
    check(original->empty() && original->overlay().empty() && original->conflicts().empty(),
          "Original-Modus: keine Mods, keine Dateien (und damit kein Lua)");
    const GameData d = w.data(*original);
    check(read(d, "levels/a.txt") == "orig-a", "Original-Modus: das Spiel liest seine eigene Datei");
}

SILVER_TEST(mods_default_is_no_mods) {
    const World w("default");
    write_mod(w.mods, "m", "[mod]\nname = M\n", {{"silver/levels/a.txt", "M"}});
    check(ModSet::load(w.mods, LoadMode::Normal)->empty(),
          "ohne load_order.txt: kein Mod, auch wenn ein Ordner da ist");
    write_text(path_join(w.mods, "load_order.txt"), "# m\n");
    check(ModSet::load(w.mods, LoadMode::Normal)->empty(), "nur ausgeschaltete Zeilen: kein Mod");
    check(ModSet::load(w.tmp.sub("gibt-es-nicht"), LoadMode::Normal)->empty(), "ohne mods-Ordner: kein Mod");
    write_text(path_join(w.mods, "load_order.txt"), "fehlt\nm\n");
    const std::shared_ptr<const ModSet> set = ModSet::load(w.mods, LoadMode::Normal);
    check(set->mods().size() == 1 && set->skipped().size() == 1, "fehlender Ordner wird übersprungen und gemeldet");
}

SILVER_TEST(mods_load_order_format) {
    const std::vector<LoadLine> lines =
        parse_load_order("# comment words\n\nfirst\n  second  \r\n# third\nfirst\n../evil\na/b\nC:\\x\n.hidden\n");
    check(lines.size() == 4, "Kommentar mit Leerzeichen zählt als ausgeschalteter Name, Müll fällt weg");
    check(lines[1].folder == "first" && lines[1].enabled && lines[2].folder == "second" && lines[2].enabled &&
              lines[3].folder == "third" && !lines[3].enabled,
          "Reihenfolge, Leerraum, # = aus, doppelte Zeile zählt einmal");
    check(!valid_folder_name("..") && !valid_folder_name("a/b") && !valid_folder_name("con") &&
              valid_folder_name("mein mod"),
          "Ordnernamen: kein Pfad, kein Gerätename");
    const std::string text = format_load_order({{"x", true}, {"y", false}});
    check(text.find("\nx\n") != std::string::npos && text.find("\n# y\n") != std::string::npos,
          "geschrieben wie gelesen");
    const std::vector<LoadLine> back = parse_load_order(text);
    check(back.size() >= 2 && back[back.size() - 2].folder == "x" && back[back.size() - 2].enabled &&
              back.back().folder == "y" && !back.back().enabled,
          "Schreiben und Lesen sind Umkehrungen (die Kopfzeilen sind Kommentare)");
}

SILVER_TEST(mods_scan_and_save) {
    const World w("scan");
    write_mod(w.mods, "zeta", "[mod]\nname = Zeta\n");
    write_mod(w.mods, "alpha", "[mod]\nname = Alpha\nversion = 2\nauthor = Me\ndescription = Does a thing\n");
    write_mod(w.mods, "mid", "");
    write_text(path_join(w.mods, "load_order.txt"), "# comment\nzeta\n# mid\n");
    std::vector<ModInfo> list = scan_mods(w.mods);
    check(list.size() == 3 && list[0].folder == "zeta" && list[0].enabled && list[1].folder == "mid" &&
              !list[1].enabled && list[2].folder == "alpha" && !list[2].enabled,
          "erst load_order.txt, dann übrige Ordner nach Namen, die neuen ausgeschaltet");
    check(list[2].name == "Alpha" && list[2].version == "2" && list[2].author == "Me" &&
              list[2].description == "Does a thing",
          "Beschreibung aus mod.ini");
    check(list[1].name == "mid" && !list[1].has_ini, "ohne mod.ini gilt der Ordnername");
    list[2].enabled = true;
    check(move_mod(list, 2, -1) == 1 && list[1].folder == "alpha" && move_mod(list, 0, -1) == 0 &&
              move_mod(list, 2, 1) == 2,
          "hoch, runter, an den Rändern bleibt es stehen");
    check(save_load_order(w.mods, list), "load_order.txt schreiben");
    const std::vector<ModInfo> again = scan_mods(w.mods);
    check(again.size() == 3 && again[0].folder == "zeta" && again[1].folder == "alpha" && again[1].enabled &&
              again[2].folder == "mid" && !again[2].enabled,
          "gelesen kommt dieselbe Reihenfolge mit denselben Haken zurück");
    check(ModSet::load(w.mods, LoadMode::Normal)->mods().size() == 2, "die Engine lädt genau die angehakten");
}

SILVER_TEST(mods_manifest_versions) {
    const World w("manifest");
    write_mod(w.mods, "future", "[mod]\nname = Future\nmin_engine = 99\n", {{"silver/levels/a.txt", "F"}});
    write_mod(w.mods, "newapi", "[mod]\nname = NewApi\nscript = main.lua\napi = 99\n",
              {{"silver/levels/b.txt", "N"}, {"main.lua", ""}});
    write_mod(w.mods, "noapi", "[mod]\nname = NoApi\nscript = main.lua\n",
              {{"silver/levels/c.txt", "C"}, {"main.lua", ""}});
    write_mod(w.mods, "nofile", "[mod]\nname = NoFile\nscript = main.lua\napi = 1\n");
    write_mod(w.mods, "fine", "[mod]\nname = Fine\nmin_engine = 0.1\nscript = main.lua\napi = 1\n", {{"main.lua", ""}});
    write_text(path_join(w.mods, "load_order.txt"), "future\nnewapi\nnoapi\nnofile\nfine\n");
    const std::shared_ptr<const ModSet> set = ModSet::load(w.mods, LoadMode::Normal);
    check(set->mods().size() == 3 && set->skipped().size() == 2, "min_engine und api zu neu: der ganze Mod fällt weg");
    check(set->skipped()[0].find("needs engine 99") != std::string::npos &&
              set->skipped()[1].find("needs Lua API 99") != std::string::npos,
          "Grund im Klartext: " + set->skipped()[0] + " / " + set->skipped()[1]);
    check(set->mods()[0].name == "NoApi" && !set->mods()[0].script_ok && !set->mods()[0].note.empty() &&
              set->overlay().count("silver/levels/c.txt") == 1,
          "script ohne api: die Dateien laden, das Skript nicht");
    check(!set->mods()[1].script_ok && set->mods()[1].note.find("missing") != std::string::npos, "Skriptdatei fehlt");
    check(set->mods()[2].script_ok && set->mods()[2].note.empty(), "passendes Skript");
    // Der Launcher sieht auch die, die nicht laden.
    const std::vector<ModInfo> all = scan_mods(w.mods);
    check(all.size() == 5 && !all[0].participates && !all[1].participates && all[4].participates,
          "scan_mods zeigt alle");
}
