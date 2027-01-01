// Spieldaten und Regeln (engine/gamedata, docs/module-spieldaten.md): Figurenskripte, Animationstabellen,
// Gegenstände, Zauber, Gegner, Verweise der Raumskripte. Filter: silver_test.exe <spiel> gamedata
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/animation.h"
#include "assets/game_data.h"
#include "assets/model.h"
#include "assets/sprite_sheet.h"
#include "check.h"
#include "core/file.h"
#include "game/animation_set.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "gamedata/data_script.h"
#include "gamedata/game_database.h"
#include "gamedata/rules.h"

using namespace silver;
using silver::test::check;

namespace {

const GameDatabase& database(const std::string& game_dir) {
    static std::unique_ptr<GameDatabase> db;
    static std::string dir;
    if (!db || dir != game_dir) {
        db.reset(new GameDatabase(load_game_database(GameData(game_dir))));
        dir = game_dir;
    }
    return *db;
}

std::string str(int v) {
    return std::to_string(v);
}

// Höchstens n Beispiele für eine Fehlermeldung.
struct Examples {
    std::string text;
    int count = 0;
    void add(const std::string& s) {
        if (count++ < 8) text += (text.empty() ? "" : ", ") + s;
    }
    std::string sum() const { return str(count) + (count ? " (" + text + ")" : ""); }
};

}  // namespace

SILVER_TEST_DATA(gamedata_char_scripts) {
    const GameDatabase& db = database(game_dir);
    int scripts = 0, with_stats = 0;
    Examples errors;
    for (const CharacterInfo& c : db.characters) {
        if (c.script.empty()) continue;
        ++scripts;
        with_stats += c.has_stats ? 1 : 0;
        if (!c.script_error.empty()) errors.add(c.name + ": " + c.script_error);
    }
    std::printf("     %zu Figurenordner, %d mit Skript, %d mit Werten\n", db.characters.size(), scripts, with_stats);
    check(scripts >= 150, "Figurenskripte gefunden: " + str(scripts));
    check(errors.count == 0, "alle Figurenskripte ohne Fehler ausgewertet, Fehler: " + errors.sum());
    // Werte wie in silver-sct out/albert.tsct und out/david.tsct (dort nur gelesen).
    const CharacterInfo* albert = db.character("albert");
    check(albert && albert->stats.strength == 48 && albert->stats.hp == 30 && albert->stats.armour == 42,
          "albert: STRENGTH 48, HP 30, ARMOUR_CLASS 42");
    const CharacterInfo* david = db.character("david");
    check(david && david->stats.level == 1 && david->stats.strength == 46 && david->stats.dexterity == 34 &&
              david->stats.ranged == 31 && david->stats.wisdom == 25 && david->stats.constitution == 38 &&
              david->stats.hp == 96 && david->stats.magic == 37 && david->stats.armour == 11 &&
              david->stats.body_height == 228,
          "david: Werte 1 46 34 31 25 38 96 37 11, +48 = 228");
    // Heldentabelle (charstat.sct): David hat die Kennung 65536 wie in den Raumskripten, sechs Helden.
    check(david && david->handle == 65536 && david->hero && david->display_name == "David",
          "david: Kennung 65536, Held, Anzeigename David");
    int heroes = 0;
    std::string names;
    for (const CharacterInfo& c : db.characters)
        if (c.hero) ++heroes, names += c.name + " ";
    check(heroes == 6, "sechs Helden in valid_hero_list_p: " + names);
    // +48 ist bei den menschlichen Helden 228 wie der Weg von walk.anm, beim Golem Jug 250.
    int human228 = 0;
    for (const CharacterInfo& c : db.characters)
        if (c.hero && c.stats.body_height == 228) ++human228;
    const CharacterInfo* jug = db.character("jug");
    check(human228 == heroes - 1 && jug && jug->stats.body_height == 250, "Helden: +48 = 228, nur Jug 250");
}

SILVER_TEST_DATA(gamedata_anim_tables) {
    const GameDatabase& db = database(game_dir);
    check(db.move_slot_names.size() == 165, "gen_anim: 165 Bewegungsplätze");
    check(db.move_slot_names.size() > 84 && db.move_slot_names[0] == "UStand" && db.move_slot_names[2] == "Walk" &&
              db.move_slot_names[8] == "Run" && db.move_slot_names[38] == "DieTwist" &&
              db.move_slot_names[106] == "shldup",
          "gen_anim: Platz 0 UStand, 2 Walk, 8 Run, 38 DieTwist, 106 shldup");
    check(db.attack_groups.size() == 5 && db.attack_groups[0].size() == 28, "gen_anim: 5 Angriffsgruppen zu 28");
    int attacks = 0;
    for (const auto& g : db.attack_groups)
        for (const AttackAnim& a : g) attacks += a.name.empty() ? 0 : 1;
    check(attacks == 81, "gen_anim: 81 belegte Angriffsplätze, gezählt " + str(attacks));
    // Spezialangriffe: Code (3 << 16) | Platz auf den Plätzen 20 bis 27 aller Gruppen.
    bool specials = true;
    for (const auto& g : db.attack_groups)
        for (int s = 20; s < 28; ++s) specials = specials && g[size_t(s)].code == ((3 << 16) | s);
    check(specials, "Spezialangriffe: Code 3:20 bis 3:27");
    // Fehler im Original: Platz 9 der Schwertgruppe heißt wie Platz 8 "rchp180a"; rchp180c.anm gibt es, wird aber
    // von keiner Tabelle genannt.
    check(db.attack_groups[2][9].name == "rchp180a" && db.attack_groups[2][8].name == "rchp180a",
          "gen_anim: Platz 8 und 9 der Gruppe 2 beide rchp180a");

    // Jeder Name aller Tabellen und Überschreibungen findet eine Datei, und jede Datei ist lesbar.
    GameData data(game_dir);
    Examples missing, unreadable;
    std::set<std::string> files;
    int entries = 0;
    for (const CharacterInfo& c : db.characters)
        for (const std::vector<AnimEntry>* list : {&c.anims.move, &c.anims.attack, &c.anims.script})
            for (const AnimEntry& e : *list) {
                if (e.name.empty()) continue;
                ++entries;
                if (e.file.empty())
                    missing.add(c.name + ":" + e.name + "@" + str(e.slot));
                else
                    files.insert(e.file);
            }
    for (const std::string& f : files) {
        try {
            std::vector<uint8_t> b = read_file(data.path(f));
            Animation a = parse_animation({b.data(), b.size()});
            (void)a;
        } catch (const std::exception& ex) {
            unreadable.add(f + ": " + ex.what());
        }
    }
    std::printf("     %d Einträge, %zu Dateien\n", entries, files.size());
    // Einzige Lücke im Original: draco.sct setzt auf Platz 2 "dogwalk", das es nur in anderen Ordnern gibt
    // (chars/hound, chars/bear, ...), weder in chars/draco noch in chars/anims.
    check(missing.count == 1 && missing.text == "draco:dogwalk@2",
          "alle Animationsnamen der Tabellen haben eine Datei bis auf draco:dogwalk, fehlend: " + missing.sum());
    check(unreadable.count == 0, "alle Animationsdateien der Tabellen lesbar, Fehler: " + unreadable.sum());

    // Überschreibungen wie in den Dateien (silver-sct out/david.tsct, beth.tsct, bear.tsct).
    const CharacterInfo* david = db.character("david");
    check(david && david->anims.move[57].name == "confused" && david->anims.move[59].name == "LookOut" &&
              david->anims.move[59].file == "chars/david/lookout.anm",
          "david: Platz 57 confused, 59 LookOut aus dem eigenen Ordner");
    const AnimEntry* back = david ? david->anims.find(AnimAction::AttackBack) : nullptr;
    check(back && back->file == "chars/david/revslice.an2", "david: Rückhand = chars/david/revslice.an2");
    const CharacterInfo* beth = db.character("beth");
    check(beth && beth->anims.move[0].name == "stdstill" && beth->anims.move[2].name == "bethwalk" &&
              beth->anims.move[2].file == "chars/beth/bethwalk.anm",
          "beth: Platz 0 stdstill, Platz 2 bethwalk");
    const CharacterInfo* bear = db.character("bear");
    check(bear && bear->anims.move[0].name == "dogbob" && bear->anims.move[38].name == "Dogdead" &&
              bear->anims.attack.size() == 3 && bear->anims.attack[0].slot == 0 && bear->anims.attack[2].slot == 10,
          "bear: dogbob, Dogdead, 3 eigene Angriffe auf Platz 0, 1, 10");
}

SILVER_TEST_DATA(gamedata_figures_stand_walk) {
    const GameDatabase& db = database(game_dir);
    // Figur = Ordner mit Modell und Werten aus dem Skript (Helden, Bewohner, Gegner). Jede braucht stehen und gehen.
    int figures = 0;
    Examples bad;
    for (const CharacterInfo& c : db.characters) {
        if (c.model.empty() || !c.has_stats) continue;
        ++figures;
        if (!c.anims.find(AnimAction::Stand) || !c.anims.find(AnimAction::Walk)) bad.add(c.name);
    }
    // draco: Gehen fehlt im Original (siehe gamedata_anim_tables), der Drache fliegt (Platz 8 "dracofly").
    check(figures >= 140, "Figuren mit Modell und Werten: " + str(figures));
    check(bad.count == 1 && bad.text == "draco", "jede Figur hat stehen und gehen, bis auf draco: " + bad.sum());
    const CharacterInfo* david = db.character("david");
    check(david && std::fabs(david->height - 231) < 1, "david: 231 Einheiten hoch (docs/module-figuren.md)");
}

SILVER_TEST_DATA(gamedata_walk_speed) {
    const GameDatabase& db = database(game_dir);
    const CharacterInfo* david = db.character("david");
    check(david && david->walk_frames == rules::kWalkCycleFrames &&
              std::fabs(david->walk_distance - rules::kWalkCycleDistance) < 0.5f,
          "walk.anm: 228 in 30 Bildern, gemessen " +
              (david ? str(int(david->walk_distance)) + " in " + str(david->walk_frames) : std::string("-")));
    check(david && david->run_distance > david->walk_distance, "laufen legt je Zyklus mehr Weg zurück als gehen");
    check(david && std::fabs(rules::walk_speed(*david) - 228.0f) < 1.0f,
          "Gehgeschwindigkeit 228 Einheiten/s bei 30 Bildern/s (Original-Takt, ein Körper je Sekunde)");
}

SILVER_TEST_DATA(gamedata_items) {
    const GameDatabase& db = database(game_dir);
    GameData data(game_dir);
    check(db.items.size() == 122, "item_table: 122 Gegenstände, gelesen " + str(int(db.items.size())));
    // Reihenfolge wie silver-sct items.md: 0 Feuer, 16 Kurzschwert, 32 Heiltrank, 48 Holzschild, 56 Goldschlüssel.
    check(db.item(0) && db.item(0)->key == "F_MAGIC" && db.item(16) && db.item(16)->key == "S_SWORD" && db.item(32) &&
              db.item(32)->key == "H_POTION" && db.item(48) && db.item(48)->key == "W_SHIELD" && db.item(56) &&
              db.item(56)->key == "GOLD_KEY",
          "Gegenstände 0, 16, 32, 48, 56: F_MAGIC, S_SWORD, H_POTION, W_SHIELD, GOLD_KEY");
    check(db.item(16) && db.item(16)->text == "Kurzschwert" && db.item(16)->has_damage && db.item(16)->damage[0] == 7 &&
              db.item(16)->damage[3] == 10 && db.item(16)->reach == 160,
          "Kurzschwert: Text aus global.eng, Schaden 7 5 5 10, Reichweite 160");
    check(db.item(55) && db.item(55)->value_a == 10000 && db.item(48)->value_a == 40,
          "Schildstärke Holz 40, Diamant 10000");

    // Alle Gegenstandsnummern aus den Raumskripten (feste Argumente) liegen in der Tabelle.
    Examples outside;
    for (const auto& r : db.refs.items)
        if (!db.item(r.first)) outside.add(str(r.first));
    std::printf("     %d Aufrufe, %d nicht fest, %zu Nummern\n", db.refs.item_calls, db.refs.item_calls_dynamic,
                db.refs.items.size());
    check(db.refs.items.size() > 50, "Raumskripte nennen Gegenstände: " + str(int(db.refs.items.size())));
    check(outside.count == 0, "alle Gegenstandsnummern der Raumskripte in item_table, außerhalb: " + outside.sum());
    // Auch die Gegenstände der Gegnereinträge und Figureninventare.
    Examples bad_enemy;
    for (const EnemyType& e : db.enemies)
        for (const EnemyItem& i : e.items)
            if (!db.item(i.item)) bad_enemy.add(e.template_name + ":" + str(i.item));
    check(bad_enemy.count == 0, "alle Gegenstände der Gegnereinträge in item_table: " + bad_enemy.sum());

    // Symbole zeigen auf vorhandene Bilder.
    std::map<std::string, size_t> frames;
    Examples bad_icon;
    int icons = 0;
    for (const ItemInfo& it : db.items) {
        if (it.icon.sheet.empty()) continue;
        ++icons;
        if (!frames.count(it.icon.sheet)) {
            std::vector<uint8_t> f = read_file(data.path("sprites/" + it.icon.sheet + ".spr"));
            frames[it.icon.sheet] = parse_sprite_sheet({f.data(), f.size()}).frames.size();
        }
        if (it.icon.frame < 0 || size_t(it.icon.frame) >= frames[it.icon.sheet]) bad_icon.add(str(it.id));
    }
    check(icons >= 100 && bad_icon.count == 0, "Symbole: " + str(icons) + " vorhanden, ungültig " + bad_icon.sum());
    // Feste Paare aus dem Bildvergleich (docs/module-spieldaten.md).
    check(db.item(0)->icon.sheet == "p_main" && db.item(0)->icon.frame == 8 && db.item(40)->icon.sheet == "p_pack" &&
              db.item(40)->icon.frame == 16 && db.item(85)->icon.sheet == "c_items" && db.item(85)->icon.frame == 2 &&
              db.item(88)->icon.sheet == "p_misc" && db.item(88)->icon.frame == 0,
          "Symbole: Feuer p_main 8, Apfel p_pack 16, Gold c_items 2, Mondstab p_misc 0");
    // Modelle: jeder Modellname bis auf die ohne Datei (Kugeln, 1horn, borb) findet ein CHR.
    Examples no_model;
    for (const ItemInfo& it : db.items)
        if (!it.model_name.empty() && it.model.empty()) no_model.add(it.model_name);
    std::printf("     Modellnamen ohne Datei: %s\n", no_model.sum().c_str());
    check(no_model.count <= 9, "höchstens 9 Modellnamen ohne CHR: " + no_model.sum());
}

SILVER_TEST_DATA(gamedata_spells) {
    const GameDatabase& db = database(game_dir);
    check(db.spells.size() == 8, "8 Kugeln");
    const char* keys[] = {"F_MAGIC", "I_MAGIC", "LF_MAGIC", "LN_MAGIC", "E_MAGIC", "A_MAGIC", "T_MAGIC", "LT_MAGIC"};
    bool ok = db.spells.size() == 8;
    for (size_t i = 0; ok && i < 8; ++i) ok = db.spells[i].key == keys[i] && db.spells[i].element == (1u << i);
    check(ok, "Kugeln in der Reihenfolge F, I, LF, LN, E, A, T, LT mit Element 1 << n");
    const SpellInfo* fire = db.spell(0);
    check(fire && fire->cost_ranged[0] == 6 && fire->cost_ranged[2] == 100 && fire->cost_area[0] == 18 &&
              fire->record_ranged[0] == 0 && fire->record_ranged[2] == 2 && fire->record_area[0] == 16 &&
              fire->record_area[2] == 18 && db.spell(7)->record_ranged[2] == 15 &&
              std::fabs(fire->level_factor[2] - 1.5f) < 1e-6f,
          "Feuer: Kosten 6..100 / 18..200, Sätze fern 0..2, Fläche 16..18, Licht fern immer 15, Faktor 1,5");
    GameData data(game_dir);
    bool files = true;
    for (const SpellInfo& s : db.spells) files = files && file_exists(data.path(s.orb_sprite)) && !s.sounds.empty();
    check(files, "jede Kugel: Kugelbild vorhanden, Töne nach Dateinamen gefunden");
    check(db.spell(2)->damage_entries.empty() && db.spell(6)->damage_entries.empty(),
          "Leben und Zeit ohne Einträge in damage.sct");
}

// Nahkampf wie die Exe (0x4967e0). Erwartungen von Hand gerechnet, kleinster und größter Wurf ohne kritischen Treffer.
SILVER_TEST(gamedata_melee_damage) {
    ItemInfo sword;
    sword.id = 16, sword.type = 1, sword.has_damage = true;
    sword.damage[0] = 7, sword.damage[1] = 5, sword.damage[2] = 5, sword.damage[3] = 10;
    sword.raw[21] = 16;
    CharStats s;
    rules::MeleeHit h;
    auto hits = [&](const ItemInfo* w, int lo, int hi, const char* what, double crit = 0.99) {
        const int a = rules::melee_damage(s, w, h, {0.0, crit}), b = rules::melee_damage(s, w, h, {0.999, crit});
        check(a == lo && b == hi, std::string(what) + ": " + str(a) + " bis " + str(b));
    };
    s.level = 1, s.strength = 46, h.base_strength = 46;
    h.code = 10, hits(&sword, 6, 7, "David, Kurzschwert, Ausfall (Platz 3 = 10): 6 bis 7");
    h.code = 28, hits(&sword, 4, 4, "David, Kurzschwert, schneller Hieb (Platz 0 = 7): 4");
    h.code = 10, h.pref_class = 0x30000, h.pref_item = 16;
    hits(&sword, 9, 11, "Lieblingswaffe mal 1,7: 9 bis 11");
    h.pref_class = -1, h.pref_item = -1;
    h.code = 28, hits(nullptr, 3, 3, "David ohne Waffe: 4 % der Grundstärke, mindestens 1 Punkt Streuung");
    h.code = 20, hits(&sword, 6, 7, "Spezial 20: fester Wert 10, Mindeststufe 1");
    s.level = 3, sword.raw[21] = 2, s.strength = 78;
    h.code = 10, hits(&sword, 7, 8, "über der Waffengrenze 2: Grundstärke 46 x 1,3 und Stufe 2");
    h.victim_weak = 0x200000, sword.element = 0x200000;
    hits(&sword, 8, 10, "Waffe gegen eine Schwäche: Grenze zählt nicht, Stufe 3 mit Stärke 78");

    // The info line of the inventory (0x496410): the same blow with the largest of numbers 0, 1 and 3, no rolls.
    h = rules::MeleeHit{}, h.base_strength = 46;
    check(rules::shown_damage(s, sword, h) == 7, "shown above the limit of the weapon: 59.8 / 52 x 12 / 2 = 6.9");
    s.level = 1, s.strength = 46;
    check(rules::shown_damage(s, sword, h) == 6, "shown on level 1: 46 / 40 x 10 / 2 = 5.75");
    h.pref_class = 0x30000, h.pref_item = 16;
    check(rules::shown_damage(s, sword, h) == 10, "shown for the favourite weapon: 5.75 x 1.7 = 9.8");
    sword.damage[2] = 90;
    check(rules::shown_damage(s, sword, h) == 10, "number 2 is left out as in the exe");
    sword.damage[2] = 5, sword.type = 2;
    check(rules::shown_damage(s, sword, h) == 0, "no melee weapon, no damage");
    sword.type = 1;

    s.level = 1, s.strength = 30, h = rules::MeleeHit{};
    h.base_strength = 30, h.foe = true, h.pref_class = 0x10000;
    h.code = 10, hits(nullptr, 10, 13, "Golem (Faustkämpfer), Code 10: 10 bis 13");
    h.code = 12, hits(nullptr, 6, 7, "Golem, Code 12: 6 bis 7");
    h.code = 10;
    check(rules::melee_damage(s, nullptr, h, {0.999, 0.02}) == 22, "Gegner kritisch bei Wurf 3 von 100: mal 1,72");
    check(rules::melee_damage(s, nullptr, h, {0.999, 0.04}) == 13, "Gegner bei Wurf 5 nicht kritisch");
    h.foe = false;
    check(rules::melee_damage(s, nullptr, h, {0.999, 0.04}) == 24, "Held kritisch bei Wurf 5 von 100: mal 1,85");

    // Spezial 27 (Mindeststufe 10) auf Stufe 1: nur Gegner werden anteilig schwächer.
    s.level = 1, s.strength = 46, h = rules::MeleeHit{}, h.base_strength = 46, h.code = 27;
    hits(&sword, 47, 69, "Held, Spezial 27 unter der Mindeststufe: voll");
    h.foe = true;
    hits(&sword, 6, 7, "Gegner, Spezial 27 auf Stufe 1: ein Zehntel");
}

// Schaden von Geschossen und Zaubern wie die Exe (0x495c10, 0x4958f0). Erwartungen von Hand gerechnet, jeweils
// kleinster und größter Wurf.
SILVER_TEST_DATA(gamedata_damage_formula) {
    const GameDatabase& db = database(game_dir);
    const auto& t = db.damage_table;
    CharStats s;
    auto shot = [&](int rec, bool magic, bool foe, int lo, int hi, const char* what, int base = 0, int cap = 0) {
        const int a = rules::shot_damage(t[size_t(rec)], magic, s, foe, 0.0, base, cap);
        const int b = rules::shot_damage(t[size_t(rec)], magic, s, foe, 0.999, base, cap);
        check(a == lo && b == hi, std::string(what) + ": " + str(a) + " bis " + str(b));
    };
    // Nahkampf teilt durch die Stufe aus Wort 21: keine Handwaffe darf 0 haben.
    for (int id = 0; const ItemInfo* it = db.item(id); ++id)
        if (it->type == 1 || it->type == 7)
            check(it->raw[21] >= 1 && it->raw[21] <= 16,
                  "Gegenstand " + str(id) + " Stufengrenze " + str(it->raw[21]) + " in 1 bis 16");
    s.level = 1, s.ranged = 40;
    shot(34, false, false, 10, 13, "Langbogen Stufe 1, RANGED 40: 10 bis 13");
    s.level = 8, s.ranged = 999;
    shot(34, false, false, 20, 28, "Langbogen Stufe 8, Waffengrenze 6, RANGED der Stufe 1 = 30: 20 bis 28", 30, 6);
    s.level = 1, s.ranged = 400;
    shot(31, false, false, 3, 3, "Schleuder: Höchstwert 3");
    s.level = 3, s.wisdom = 68;
    shot(0, true, false, 26, 37, "Feuerball Stufe 3, WISDOM 68: 26 bis 37");
    s.level = 1, s.wisdom = 1;
    shot(14, true, false, 3, 3, "ohne Abschwächung 3");
    shot(14, true, true, 2, 2, "Gegner unter der Stufe des Satzes: mindestens 1, mit Wurf 2");
    s.wisdom = 40;
    const int a = rules::area_damage(t[16], s, 0.0), b = rules::area_damage(t[16], s, 0.999);
    check(a == 6 && b == 7, "Feuerfläche Stufe 1 unter Stufe 2 halbiert: " + str(a) + " bis " + str(b));

    // Feuerdämon: Verfolger Satz 46, Salve Satz 0, mit seinen Werten aus charstat.
    const CharacterInfo* demon = db.character("demonb");
    check(demon && demon->has_stats, "demonb mit Werten");
    if (!demon) return;
    std::printf("     demonb Stufe %d WISDOM %d: Verfolger %d bis %d, Salve %d bis %d\n", demon->stats.level,
                demon->stats.wisdom, rules::shot_damage(t[46], true, demon->stats, true, 0.0),
                rules::shot_damage(t[46], true, demon->stats, true, 0.999),
                rules::shot_damage(t[0], true, demon->stats, true, 0.0),
                rules::shot_damage(t[0], true, demon->stats, true, 0.999));
    for (const char* who : {"david", "sekune", "vivienne"})
        if (const CharacterInfo* c = db.character(who))
            std::printf("     %s Stufe %d WISDOM %d RANGED %d Rüstung %d\n", who, c->stats.level, c->stats.wisdom,
                        c->stats.ranged, c->stats.armour);
}

SILVER_TEST_DATA(gamedata_enemies) {
    const GameDatabase& db = database(game_dir);
    check(db.enemies.size() == 216, "chartemp: 216 Gegnertypen, gelesen " + str(int(db.enemies.size())));
    check(db.enemy(8) && db.enemy(8)->template_name == "fsgrunt" && db.enemy(8)->long_name == "grunt" &&
              db.enemy(9)->long_name == "devious_grunt" && db.enemy(8)->items.size() == 1 &&
              db.enemy(8)->items[0].item == 17,
          "Gegner 8 fsgrunt/grunt mit Schwert 17, 9 devious_grunt");
    check(db.enemy(14)->items.size() == 2 && db.enemy(14)->items[1].item == 48, "Hauptmann: Schwert und Holzschild");
    check(db.enemy(8)->ai_level == 2 && db.enemy(9)->ai_level == 3 && db.enemy(10)->ai_level == 1 &&
              db.enemy(101)->ai_level == 4 && db.enemy(103)->ai_level == 0,
          "KI-Stufe: grunt 2, devious 3, heroic 1, cowardly 4, bezerk 0");
    // In der Gruppe der KI-Art kann ein Paar mit Schlüssel 7 stehen (Art 14: Sprungwahrscheinlichkeit 40 bis 100);
    // die Stufe ist der Wert des Verhaltensmoduls 7.
    Examples odd;
    for (const EnemyType& e : db.enemies)
        if (e.ai_level > 4) odd.add(e.long_name);
    check(odd.count == 0, "KI-Stufe nie über 4: " + odd.sum());
    check(db.enemy(83)->ai_level == 1 && db.enemy(162)->ai_level == 4 && db.enemy(155)->ai_level == -1,
          "KI-Stufe: plague_boss 1, flayer 4, beholder_purple ohne");
    Examples outside, no_char;
    for (const auto& r : db.refs.enemies)
        if (!db.enemy(r.first)) outside.add(str(r.first));
    for (const EnemyType& e : db.enemies)
        if (e.created > 0 && e.character < 0) no_char.add(e.template_name);
    check(outside.count == 0, "alle Gegnernummern der Raumskripte in chartemp: außerhalb " + outside.sum());
    std::printf("     verwendete Gegnertypen ohne Figurenordner: %s\n", no_char.sum().c_str());
    check(no_char.count <= 6, "verwendete Gegnertypen ohne Figurenordner höchstens 6: " + no_char.sum());
}

SILVER_TEST(gamedata_rules) {
    CharStats a, d;
    a.dexterity = 34, a.strength = 46, d.dexterity = 10, d.armour = 6;
    check(rules::shield_left(40, 15) == 25, "Schild fängt 15 ab, bleibt 25");
    check(rules::shield_left(25, 30) == 0, "Schild bricht");
    check(rules::apply_armour(100, d) == 94, "Rüstung 6: 100 -> 94");
    ItemInfo sword;
    sword.has_damage = true;
    sword.damage[0] = 7, sword.damage[1] = 5, sword.damage[2] = 5, sword.damage[3] = 10;
    check(rules::orb_level(0) == 0 && rules::orb_level(20) == 1 && rules::orb_level(60) == 2,
          "Kugelstufen nach Einsätzen");
    check(rules::xp_for_level(1) == 0 && rules::xp_for_level(2) == 200, "Erfahrung je Stufe");
}

// One load of the database per game folder and process, about a second each: the session's characters, magic and the
// game view (app/game_view.cpp) share it. Before, each kept a copy of its own, and the first spell loaded another one.
SILVER_TEST_DATA(gamedata_loaded_once) {
    const GameData data(game_dir);
    game::GameSession s(data);
    const GameDatabase& db = shared_game_database(data);
    check(s.characters().database() == &db, "the characters of the session use the shared database");
    check(&s.magic().db() == &db, "magic uses the shared database");
    check(&shared_game_database(GameData(game_dir)) == &db, "another GameData of the same folder gets the same one");
}

// A folder whose database does not load is tried once per process, as before the shared database: every session asks
// again, and a new attempt would cost about a second each time. So the second call throws the first error, even when
// the folder has changed in between and a new load would fail in another way.
SILVER_TEST(gamedata_failed_load_is_kept) {
    const std::string dir = join_path(executable_dir(), "test_broken_database");
    const std::string anims = join_path(dir, "silver/chars/anims");
    const std::string table = join_path(anims, "gen_anim.sct");
    remove_file(table);  // left over by a crashed run
    const GameData data(dir);
    auto error = [&data] {
        try {
            shared_game_database(data);
        } catch (const std::exception& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    const std::string first = error();
    check(!first.empty(), "a folder without gen_anim.sct does not load");
    make_dirs(anims);
    write_file(table, std::vector<uint8_t>(16, 0xFF));
    const std::string second = error();
    check(second == first, "the same error again, not a new load: " + second);
    check(game::CharacterLibrary(data).database() == nullptr, "the characters fall back to the heuristic");
    remove_file(table);
    for (const std::string& folder : {anims, join_path(dir, "silver/chars"), join_path(dir, "silver"), dir})
        remove_dir(folder);
}
