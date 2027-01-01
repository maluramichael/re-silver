#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace silver {

class GameData;

// Spieldaten und Regeln (docs/module-spieldaten.md): Figuren, Animationen je Aktion, Gegenstände, Zauber, Gegner,
// gelesen aus den Datenskripten des Originals (chars/anims/gen_anim.sct, chars/items/weapons.sct,
// chars/chartemp.sct, chars/charstat.sct, chars/damage.sct, chars/extra.sct, Figurenskripte
// chars/<name>/<name>.sct) und den Raumskripten. Hängt nur von engine/assets, dem Skriptleser und der VM ab, nicht
// von engine/game. Alles sind einfache Strukturen; jede Angabe trägt ihren Stand.
//
// Namen der Spielvariablen, Tabellen und Funktionen nach silver-reversing-sct (nur gelesen, ohne Lizenz):
// docs/catalog/gamevars.md, items.md, enemies.md, characters.md, out/*.tsct.

// Stand einer Angabe wie in docs/: belegt (an den Dateien geprüft, im Test), vermutet (Deutung ohne Gegenprobe),
// eigene Regel (nicht belegbar, im Handbuch begründete eigene Festlegung), offen (unbekannt).
enum class Evidence : uint8_t { Proven, Assumed, OwnRule, Open };
const char* evidence_label(Evidence e);  // "belegt", "vermutet", "eigene Regel", "offen"

// ---------------------------------------------------------------------------------------------------------------
// Animationen

// Aktion, für die eine Animation steht. Die Zuordnung der Plätze in gen_anim.sct zu Aktionen ist vermutet (nach
// den Namen der Animationen auf dem Platz und den Überschreibungen in den Figurenskripten), siehe
// move_slot_action() und attack_slot_action().
enum class AnimAction : uint8_t {
    None,
    Stand,
    Walk,
    WalkStart,
    Run,
    RunStart,
    TurnLeft90,
    TurnRight90,
    TurnLeft180,
    TurnRight180,
    Idle,
    CombatStand,
    Skid,
    Step,
    DodgeBack,
    DodgeRight,
    DodgeLeft,
    Parry,
    Hit,
    HitBack,
    HitLeft,
    HitRight,
    HitAbove,
    KnockDown,
    Dazed,
    Electrocuted,
    Unconscious,
    GetUp,
    Death,
    Equip,
    Sheathe,
    Drink,
    Eat,
    Throw,
    ShieldEquip,
    ShieldDisarm,
    ShieldUp,
    ShieldHold,
    ShieldDown,
    BowEquip,
    BowDisarm,
    BowAim,
    BowShoot,
    CastRanged,
    CastArea,
    MagicAim,
    Conjure,
    Birth,
    Talk,
    Yes,
    No,
    Gesture,
    Jump,
    Fall,
    Land,
    Duck,
    AttackQuick,
    AttackTurn,
    AttackLunge,
    AttackOverhead,
    AttackBack,
    AttackSwipeLeft,
    AttackSwipeRight,
    AttackUp,
    Special,
    Count
};
const char* anim_action_name(AnimAction a);  // deutsch: "stehen", "gehen", ...

enum class AnimTable : uint8_t { Move, Attack, Script };

// Angriffssatz aus gen_anim.sct (attack_anims_table_pp, 10 Wörter) oder aus einer Überschreibung im Figurenskript
// (override_attack_anims_table). Wörter 0 und 2 bis 9 roh; Bedeutungen vermutet:
//   code       Wort 0: niederwertiges Halbwort 28 bis 32 oder Platznummer (6 bis 9, 16, 17), höherwertiges 1 bei
//              Gegnern, 3 bei Spezialangriffen (Platz 20 bis 27)
//   node       Wort 4: Knoten, mit dem getroffen wird (vermutet: ULPunch 23, URPunch 19, Tritt "kiki" 34,
//              Schwerter 19, Bär 8)
//   hit_from, hit_to   Wörter 5 und 6: Bildfenster des Treffers (vermutet, alle innerhalb der Animation)
struct AttackAnim {
    int32_t code = 0;
    std::string name;
    int32_t raw[10] = {};
    int node = -1;
    int hit_from = 0, hit_to = 0;
};

struct AnimEntry {
    AnimTable table = AnimTable::Move;
    int slot = -1;   // Platz in der Tabelle (Bewegung 0 bis 164, Angriff 0 bis 27), -1 bei Script
    int group = -1;  // Angriff: Gruppe 0 bis 4 der allgemeinen Tabelle, -1 bei Überschreibung
    AnimAction action = AnimAction::None;
    std::string name;    // Animationsname wie im Skript ("stdstill", "RevSlice")
    std::string file;    // aufgelöste Datei unter silver/ ("chars/david/revslice.an2"), leer wenn keine
    std::string source;  // Herkunft: "gen_anim.sct Platz 2", "beth.sct Überschreibung Platz 0", ...
    Evidence evidence = Evidence::Assumed;  // Stand der Zuordnung Aktion <-> Animation
    AttackAnim attack;                      // nur bei table == Attack
};

// Animationen einer Figur: alle 165 Bewegungsplätze (mit Überschreibungen der Figur), die Angriffe und die Gesten
// aus den Raumskripten (play_char_anim mit Dateien im Ordner der Figur).
struct AnimationSet {
    std::vector<AnimEntry> move;    // Index = Platz, immer 165 Einträge (name leer, wenn der Platz leer ist)
    std::vector<AnimEntry> attack;  // eigene Angriffe der Figur (override_attack_anims_table) oder, ohne solche,
                                    // alle Gruppen der allgemeinen Tabelle, aufgelöst im Ordner der Figur (welche
                                    // Gruppe zu welcher Waffe gehört, ist offen; Gruppe 0 Faust, 3 "Two")
    std::vector<AnimEntry> script;  // Gesten aus Raumskripten

    // Erster Eintrag mit dieser Aktion und vorhandener Datei (zuerst Bewegung, dann Angriff, dann Skript).
    const AnimEntry* find(AnimAction a) const;
    std::vector<const AnimEntry*> all(AnimAction a) const;
};

// ---------------------------------------------------------------------------------------------------------------
// Figuren

// Werte einer Figur aus Skript 0 ihres Figurenskripts (Felder an character_stats_p, Namen nach silver-sct
// gamevars.md; Byteversatz in Klammern). belegt: die Zuweisungen stehen so in den Dateien (albert: STRENGTH 48,
// HP 30, ARMOUR_CLASS 42, Test). Bedeutung der Werte vermutet nach den Namen.
struct CharStats {
    int level = 0;         // +4
    int strength = 0;      // +8
    int dexterity = 0;     // +12
    int ranged = 0;        // +16
    int wisdom = 0;        // +20
    int constitution = 0;  // +24
    int hp = 0;            // +28
    int magic = 0;         // +32
    int armour = 0;        // +44 ARMOUR_CLASS
    // Körpermaße für den Nahkampf (belegt, Exe 0x484490, 0x483aa0): Höhe (Menschen 228, Imps 150, Feuerdämon 400)
    // und Radius (meist 60).
    int body_height = 0;  // +48
    int body_radius = 0;  // +52
};

struct ObjectField {
    uint32_t ptr = 0;     // Art-4-Zeiger (3 character_stats_p, 5 character_movement_p, 7 object_p, ...)
    uint32_t offset = 0;  // Byteversatz
    int32_t value = 0;
    std::string label;  // "STRENGTH", "*character_stats_p+48", ...
};

struct CharacterInfo {
    std::string name;          // Ordner unter chars/
    std::string model;         // chars/<name>/<name>.chr, leer ohne Modell
    std::string script;        // chars/<name>/<name>.sct, leer ohne Skript
    std::string script_error;  // Ausnahme beim Auswerten (leer = in Ordnung)
    bool has_stats = false;
    CharStats stats;
    std::vector<ObjectField> fields;  // alle von Skript 0 gesetzten Felder ungleich 0
    std::vector<int> inventory;       // global_inventory_p: Gegenstandsnummern (Liste bis -1)
    int selected_weapon = -1;         // global_selected_weapon, -1 wenn nicht gesetzt
    // Maße aus dem Modell in Ruhelage (Einheiten wie im Raum, Maßstab 1, docs/module-szene.md).
    int node_count = 0;
    float height = 0, width = 0, depth = 0;
    float min_y = 0;
    // Eintrag in charstat.sct handle_names_p, wenn es einen mit diesem Namen gibt (Helden, Bewohner).
    int handle = -1;                      // Nummer im Eintrag x 65536 + 65536 = Kennung (David 65536, belegt)
    std::string handle_name;              // "DAVID"
    std::string display_name;             // zweiter Name im Eintrag ("David"), leer wenn keiner
    bool hero = false;                    // steht in valid_hero_list_p
    std::vector<std::string> anim_files;  // alle ANM/AN2 im Ordner
    AnimationSet anims;
    // Fortbewegung aus den Animationen der Plätze 2 (gehen) und 8 (laufen): Weg von Knoten 0 entlang z vom ersten
    // zum letzten Schlüssel und Bildzahl (letzte Bildnummer + 1). walk.anm: 228 in 30 Bildern (belegt, Test).
    float walk_distance = 0, run_distance = 0;
    int walk_frames = 0, run_frames = 0;
};

// Platz eines Helden im Rebellenlager haven/h_camptp: valid_hero_list_p Wörter 1 bis 4 (belegt, 0x4cbc90).
struct CampSpot {
    int32_t handle = 0;  // Figurnummer
    int32_t x = 0, y = 0, z = 0, yaw = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// Gegenstände (chars/items/weapons.sct, item_table, 24 Wörter je Eintrag)

enum class ItemKind : uint8_t {
    MagicOrb,
    Launcher,
    Thrown,
    HandWeapon,
    Shield,
    Special,
    Potion,
    Vial,
    Food,
    Key,
    MagicWeapon,
    Ring,
    Summon,
    Story,
    Other
};
const char* item_kind_name(ItemKind k);

// Symbol im Kreismenü. Wort 13 / 2 ist ein Platz in einer Gesamtliste der Symbolblätter; belegt am Bild:
// 0 bis 55 p_main.spr, 80 bis 127 p_pack.spr, 180 bis 192 c_items.spr, 200 bis 216 p_misc.spr (Feuerkugel 16 ->
// p_main 8 Flamme, Kurzschwert 80 -> p_main 40, Apfel 192 -> p_pack 16, Mondstab 400 -> p_misc 0).
// Werte ab 65536 (Gegnerwaffen wie rapier, trident) haben kein Symbol.
struct ItemIcon {
    std::string sheet;  // "p_main", leer ohne Symbol
    int frame = -1;
};

struct ItemInfo {
    int id = -1;           // Gegenstandsnummer = Index in item_table (add_item_to_char, create_item), belegt:
                           // 122 Einträge bis Wort 0 = -1
    int32_t raw[24] = {};  // Wörter roh (Zeiger als Datenadresse der VM)
    int category = 0;      // Wort 0 hohes Halbwort (vorzeichenbehaftet): 2 Kugeln, 3 Fernkampf, 4 magische
                           // Gegenstände, 6 Schilde, 7 Handwaffen, 8 Spezial, 9 Tränke, 10 Nahrung,
                           // -3 Schlüssel, -2 Rucksack und Story (Zahlen belegt, Untermenü vermutet nach
                           // Handbuch S. 10 bis 12 und den Symbolen)
    int sub_index = 0;     // Wort 0 niedriges Halbwort, laufende Nummer in der Kategorie
    int type = 0;          // Wort 1, Art: 1 Nahkampf, 2 Bogen/Schleuder, 3 Schild, 4 Trank, 5 Phiole,
                           // 6 Kugel, 7 magische Waffe, 8 Nahrung, 9 Beschwörung, 10 Spezial, 11 Wurfwaffe,
                           // 12 Ring/Amulett, 13 Schlüssel, 14 Story, 15 Magiekugel, 16 Amulett (Zahlen belegt,
                           // Deutung nach Namen und Texten vermutet)
    ItemKind kind = ItemKind::Other;
    int flags = 0;           // Wort 2 (8192 Wurfwaffen und Spezial, 16384 Gold und Köcher, 1024 Rest), offen
    int stack = 0;           // Wort 3 (Nahrung 5 bis 50, Wurfmesser 15, Äxte 35), offen
    uint32_t element = 0;    // Wort 4: Bitmaske (Kugeln 1 Feuer, 2 Eis, 4 Leben, 8 Blitz, 16 Erde, 32 Säure,
                             // 64 Zeit, 128 Licht; Spezial 256 bis 32768; Feuerschwert 1, Eisschwert 2,
                             // Blitzschwert 8; Hammer 0x100000, Klingen 0x200000), Deutung vermutet, die Masken der
                             // Ziele prüfen genau diese Bits (rules::element_damage)
    int hands = 0;           // Wort 5: 2 bei Kugeln, Bögen und Doppelschwertern, 3 bei Handwaffen (vermutet:
                             // 2 = beidhändig, Handbuch S. 11: Kugeln und Fernwaffen brauchen zwei Hände)
    int hand_node = 0;       // Wort 6 (19 Waffen, 23 Bögen und Schilde, 40 Tränke), Knoten zum Anhängen (0x5119e0)
    int second_node = 0;     // Wort 7 (23 nur bei den Doppelschwertern): Knoten der Zweitwaffe
    std::string model_name;  // Wort 8 ("shrtswrd")
    std::string model;       // chars/items/<name>.chr oder chars/<name>/<name>.chr, leer wenn keine Datei
    std::string key;         // Wort 9, Schlüssel in global.eng ("S_SWORD"), leer wenn keiner
    std::string text;        // Name aus global.eng, Windows-1252 wie in der Datei ("Kurzschwert")
    std::vector<std::string> projectiles;  // Wort 11: Nummern in extra_templates (extra.sct), hier die Modellnamen
    int scale = 0;                         // Wort 12 (90 meist), offen
    int32_t icon_value = 0;                // Wort 13
    ItemIcon icon;
    int reach = 0;            // Wort 15 (Kurzschwert 160, Breitschwert 180, Langschwert 250), vermutet Reichweite
    std::string ground_anim;  // Wort 18 ("itemspin")
    int value_a = 0;          // Wort 20 als Zahl: Nahrung 20 bis 200 (vermutet geheilte Lebenspunkte, Handbuch
                              // S. 11), Heiltrank 120, Magietrank 40, Schilde 40 bis 10000 (vermutet Schildstärke,
                              // Handbuch S. 11: Schilde nehmen unterschiedlich viel Schaden auf)
    int value_b = 0;          // Wort 21: Waffen 1 bis 12, Schilde 2 bis 10, Tränke 3000/1800/2000 (vermutet Dauer)
    int damage[4] = {};       // Handwaffen und magische Waffen: Wort 20 zeigt auf 4 Zahlen (Kurzschwert 7 5 5 10).
                              // Vermutet: Schaden je Angriffsart (0 Hieb, 1 Schwung links, 2 Schwung rechts,
                              // 3 Ausfall; 1 und 2 sind bei 8 von 11 Waffen gleich)
    bool has_damage = false;
    // Word 16 points to {float, float, flags}. The exe turns the first two into steps per tick on loading (0x4cdf2e),
    // charge = 1 / (6 * first), drain = second / 100, and moves the charge by them every tick (0x4d2470).
    double charge_per_tick = 0, drain_per_tick = 0;  // share of a full charge, 0: no record
    int charge_flags = 0;
    static constexpr int kChargeKept = 0x8000;  // each item has a charge of its own (without: one per hero and weapon)
    static constexpr int kChargeWhole = 0x400;  // usable only when full, and it reports that
    int potion_index = -1;                      // Wort 23 bei Tränken und Phiolen (0 bis 7)
};

// ---------------------------------------------------------------------------------------------------------------
// Zauber (die acht Kugeln, Gegenstände 0 bis 7)

// A level of the golem scroll (item 79), magic_upgrade_data words 1 and 3 (exe 0x4f5960, 0x50fca0).
struct GolemLevel {
    int seconds = 0;  // it stays 60 ticks for each
    int level = 0;    // level of the golem
};

struct SpellInfo {
    int orb = -1;  // 0 Feuer, 1 Eis, 2 Leben, 3 Blitz, 4 Erde, 5 Säure, 6 Zeit, 7 Licht (Reihenfolge
                   // der item_table und Texte aus global.eng, belegt)
    int item = -1;
    std::string name;  // Wort 8 ("fire")
    std::string key;   // "F_MAGIC"
    std::string text;  // aus global.eng ("Feuerzauber"), Windows-1252
    uint32_t element = 0;
    // Wort 20 zeigt auf {a1, a2, a3, b1, b2, b3, Zeiger auf 3 Sätze zu 3 Zahlen} (belegt). Vermutet: a = Magie-
    // kosten des Fernzaubers je Stufe, b = Kosten des Flächenzaubers (Handbuch S. 13: zwei Arten, 3 Stufen).
    int cost_ranged[3] = {};
    int cost_area[3] = {};
    int level_params[3][3] = {};  // je Stufe 3 Zahlen, offen (Eis Stufe 2: 2 15 3, Blitz Stufe 2 und 3: 20 1 5)
    std::string orb_sprite;       // sprites/<x>orb.spr (16 Bilder, Zuordnung nach Dateinamen)
    int icon_frame = -1;          // p_main.spr
    std::vector<std::string> projectiles;  // Modelle der Geschosse (extra.sct)
    // magic_upgrade_data: je Stufe {Symbol, a, Faktor, b}: Symbole p_misc 1 bis 3 (Schriftrollen I, II, III),
    // a 50/66/80, Faktor 1,0/1,25/1,5, b 6/8/10 (Zahlen belegt, Bedeutung offen; vermutet Stärkefaktor je Stufe).
    float level_factor[3] = {};
    // damage.sct: Sätze, deren Wort 10 das Element der Kugel ist (belegt: je Element 3 Sätze unter Nummer 16 und
    // bis 3 ab 16, Licht je einer, Leben und Zeit keine). Vermutet: die ersten für den Fernzauber, die ab 16 für
    // den Flächenzauber; Schaden = Wort 1 + Wort 2 (vermutet Treffer und Umkreis; Feuer fern 24/58/110, Fläche
    // 12/18/30). Wort 5/6 (155 345) sehen nach Radien aus (offen).
    std::vector<int> damage_entries;
    // Satz in damage_table je Stufe, -1 keiner. Fern belegt (Exe 0x47c750: Kugel und Stufe -> Geschossart -> Satz);
    // Fläche vermutet: die Sätze des Elements ab 16 mit Flächengrundschaden der Reihe nach.
    int record_ranged[3] = {-1, -1, -1};
    int record_area[3] = {-1, -1, -1};
    std::vector<std::string> sounds;  // sound/<name>.wav mit passendem Anfang (vermutet nach Dateinamen)
};

// ---------------------------------------------------------------------------------------------------------------
// Gegner (chars/chartemp.sct, character_templates_pp; Nummer = erstes Argument von create_enemy 151 und
// create_enemy_through_door 150)

struct EnemyItem {
    int item = -1;
    int equipped = 0;  // wie add_item_to_char(char, nr, Merker, ausrüsten), belegt: 0x451900 -> 0x48cba0
    int flags = 0;     // Bit 0: fällt beim Tod
    int level = 0;     // nur Kugeln: viertes Wort (vermutet Stufe)
};

struct EnemyType {
    int id = -1;
    std::string template_name;  // "fsgrunt": Vorsilbe f Feind, n neutral, h Held, b/i andere (silver-sct)
    char prefix = 0;
    std::string folder;        // chars/<folder>, Name ohne Vorsilbe, leer wenn es keinen Ordner gibt
    std::string long_name;     // zweiter Zeiger des Paares in der Liste ("devious_grunt"), belegt
    std::vector<int32_t> raw;  // Wörter des Eintrags hinter dem Namen (bis zur Zeichenkette des Namens)
    int kind = 0;              // Wort 1: 13 meist, 16 Fliegende (Biene, Fledermaus, Flügelwicht), 18 "drop_"/"fall_"
    int spawn_fx = -1;         // Wort 2: 140 bei "grow_", 69 bei "spin_in_", sonst -1 (vermutet Erscheinungseffekt)
    int spawn_param = -1;      // Wort 3
    std::vector<EnemyItem> items;  // Dreiergruppen ab Wort 4 bis -1 (belegt: Hauptmann 17 1 0 und 48 1 0, Bogen-
                                   // schütze Schwert 17 0 0 und Bogen 10 1 0; Maims lassen 83 MAGICORB fallen)
    std::vector<int32_t> ai;       // Rest: Paare in Gruppen bis -1 (offen)
    int ai_kind = -1;              // erster Wert des KI-Teils: Nummer der KI-Funktion in der Exe-Tabelle 0x6b6e50
                                   // (belegt: 19 = apocalypse, Funktion 0x4556e0 mit "APOCPT1"), -1 keine eigene
    int ai_level = -1;             // Wert des Verhaltensmoduls 7 (Exe 0x451900): grunt 2, devious 3, heroic 1,
                                   // cowardly 4, bezerk 0 (Zusammenhang mit den Langnamen belegt, Bedeutung vermutet)
    // Key 7 of behaviour module 7: how many may attack one target at a time (0x45e400). With bit 31 a random number
    // from 1 to the high half, drawn again from time to time.
    int32_t round_limit = 1;
    int character = -1;  // Index in GameDatabase::characters, -1 wenn keine Figur
    int created = 0;     // Aufrufe von create_enemy(150, 151) mit dieser Nummer in allen Raumskripten
};

// ---------------------------------------------------------------------------------------------------------------
// Verweise aus den Raumskripten (statisch: Aufrufe mit festen Argumenten)

struct ScriptRefs {
    std::map<int, int> items;                    // Gegenstandsnummer -> Zahl der Aufrufe
    std::map<int, int> enemies;                  // create_enemy, create_enemy_through_door
    std::map<std::string, int> chars;            // create_char, load_char (Name klein wie im Skript, mit Vorsilbe)
    std::map<std::string, int> anims;            // play_char_anim, load_anim (klein)
    std::map<int, int> levels;                   // set_char_lvl(char, n): n -> Zahl der Aufrufe
    std::vector<std::string> level_rooms;        // Räume mit set_char_lvl
    int item_calls = 0, item_calls_dynamic = 0;  // Aufrufe insgesamt / mit nicht festem Argument
    int files = 0;
};

// ---------------------------------------------------------------------------------------------------------------

struct GameDatabase {
    std::vector<CharacterInfo> characters;  // je Ordner unter chars/ mit Modell oder Skript, sortiert
    std::vector<ItemInfo> items;
    std::vector<SpellInfo> spells;
    GolemLevel golem_levels[3];
    std::vector<EnemyType> enemies;
    std::vector<CampSpot> camp_spots;                    // Plätze der Gefährten im Rebellenlager
    std::vector<std::string> move_slot_names;            // gen_anim.sct, 165 Plätze
    std::vector<std::vector<AttackAnim>> attack_groups;  // gen_anim.sct, 5 Gruppen x 28 Plätze
    std::vector<std::string> extra_templates;            // extra.sct (Geschossmodelle)
    std::vector<std::vector<int32_t>> damage_table;      // damage.sct, je 12 Wörter (rules.h shot_damage)
    ScriptRefs refs;
    std::vector<std::string> warnings;  // Auffälligkeiten beim Laden

    const CharacterInfo* character(const std::string& name) const;  // Ordnername, Groß/klein egal
    const ItemInfo* item(int id) const;
    const ItemInfo* item_by_key(const std::string& key) const;
    const SpellInfo* spell(int orb) const;
    const EnemyType* enemy(int id) const;
};

GameDatabase load_game_database(const GameData& data);
// The database of this game folder, loaded once per process: it never changes, so sessions, magic and the game view
// share it. Keyed by the folder; the overlay of mods is set once before the first read (app/game_shell.cpp). Throws
// like load_game_database; a folder that failed is not loaded again, every later call throws the same error.
const GameDatabase& shared_game_database(const GameData& data);

// Aktion zu einem Platz der allgemeinen Tabellen (vermutet, Begründung in docs/module-spieldaten.md).
AnimAction move_slot_action(int slot);
AnimAction attack_slot_action(int slot);

// Animationsname -> Datei: zuerst chars/<figur>/<name>.anm, dann .an2 im Ordner der Figur, dann
// chars/anims/<name>.anm (vermutet; belegt ist nur, dass alle so aufgelösten Namen der Tabellen eine Datei finden,
// siehe Test). Leer, wenn keine Datei passt.
std::string resolve_anim_file(const GameData& data, const std::string& folder, const std::string& name);

}  // namespace silver
