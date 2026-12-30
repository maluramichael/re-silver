#pragma once
#include <string>
#include <vector>

#include "gamedata/game_database.h"

namespace silver::rules {

// Spielregeln für Kampf, Magie, Erholung, Erfahrung und Fortbewegung (docs/module-spieldaten.md, Abschnitt Regeln).
//
// Das Original nennt seine Formeln nirgends: das Handbuch (manual.pdf S. 6 bis 16) beschreibt nur die Bedienung,
// die Datenskripte enthalten Werte, aber keine Rechnung. Deshalb gilt hier:
//   - Zahlen aus den Daten (Figurenwerte, Waffenschaden, Schildstärke, Zauberkosten, Nahrung) kommen aus der
//     GameDatabase; ihr Stand steht dort.
//   - Jede Rechnung, die sie verbindet, ist eine "eigene Regel", im Handbuch begründet, und alle Stellschrauben
//     stehen unten als Konstanten an einer Stelle.
//   - Ausnahme: der Schaden von Geschossen und Zaubern (shot_damage, area_damage) ist an der Exe belegt.
// Zufall kommt von außen (roll in [0, 1)), damit die Spiellogik deterministisch bleibt (docs/xp-build.md,
// Meilenstein 9).

// ---- Zeit und Fortbewegung ----
constexpr double kAnimFps =
    30.0;  // Bilder je Sekunde der ANM = Logiktakte: belegt an der Original-Exe (game_session.h)
constexpr float kWalkCycleDistance = 228;  // walk.anm, Knoten 0 in 30 Bildern: belegt (Test gamedata_walk_speed)
constexpr int kWalkCycleFrames = 30;       // belegt, ebenda
constexpr float kRunFallback = 2.0f;       // eigene Regel: ohne Laufanimation doppelte Gehgeschwindigkeit

// Einheiten je Sekunde aus der Gehanimation der Figur (Weg je Zyklus / Bilder x kAnimFps); vermutet über kAnimFps.
float walk_speed(const CharacterInfo& c);
float run_speed(const CharacterInfo& c);

// ---- Kampf (eigene Regeln) ----
// Handbuch S. 6 und 7: schneller Hieb, Schwung links/rechts, Ausfall, Rückhand, Spezial; Ausweichen und Schild
// wehren ab; S. 11: Schilde verlieren mit jedem abgefangenen Angriff Stärkepunkte und zerbrechen.
enum class AttackKind { Quick, SwipeLeft, SwipeRight, Lunge, Back, Overhead, Special };

constexpr int kRangedDivisor = 10;                    // Fernkampfbonus = RANGED / 10
constexpr int kArmourScale = 100;                     // Schaden x 100 / (100 + ARMOUR_CLASS)
constexpr int kVarianceMin = 80, kVarianceMax = 120;  // Prozent Streuung

// Was neben Werten und Waffe in einen Nahkampftreffer eingeht (Objekt und character_stats_p der Exe).
struct MeleeHit {
    int code = 10;             // Angriffscode 10 bis 31 (combat + 0x2c)
    int base_strength = 0;     // STRENGTH der Stufe 1 (+ 0xac)
    int32_t pref_class = -1;   // + 0xd8: Lieblings-Waffenklasse, 0x10000 = Fäuste
    int32_t pref_item = -1;    // + 0xdc: Lieblingswaffe (Gegenstandsnummer)
    uint32_t victim_weak = 0;  // + 0x74 des Opfers
    bool foe = false;  // Angreifer ist Gegner (Merker 8): seltener kritisch, Spezial unter Mindeststufe anteilig
};
// Schaden eines Hiebs, belegt an der Exe (0x4967e0, docs/module-kampf.md). Ohne Trefferwürfel und ohne Rüstung.
// Zwei Würfe in [0, 1): Streuung und kritischer Treffer.
struct MeleeRolls {
    double roll = 0, crit = 0;
};
// Chance in percent that the victim of a blow does not defend itself, from the exe (0x4966e0): attacker STRENGTH plus
// DEXTERITY against DEXTERITY plus ARMOUR_CLASS, 50 when equal. shield: word 21 of the victim's shield, 0 without one.
// A d100 (1 to 100) at or above it means the victim reacts.
int hit_chance(const CharStats& attacker, const CharStats& victim, int shield);
// weapon darf nullptr sein.
int melee_damage(const CharStats& attacker, const ItemInfo* weapon, const MeleeHit& hit, MeleeRolls dice);
// Damage in the info line of the inventory, from the exe (0x496410): the blow of melee_damage with the strongest number
// of the weapon and without rolls. hit gives base strength and favourite weapon. 0 when w is no melee weapon.
int shown_damage(const CharStats& attacker, const ItemInfo& w, const MeleeHit& hit);
// Eigene Regel, nur noch für Geschossarten ohne direkten Schaden in damage.sct (Mondmine, Zahn): ihre Explosion ist
// nicht gebaut.
int ranged_damage(const CharStats& attacker, int base_damage, double roll);

// Treffer eines Geschosses oder Fernzaubers, belegt an der Exe (0x495c10). rec: Satz aus damage.sct ([0] Stufe, unter
// der Gegner schwächer treffen, [1] Grundschaden, [3] 0 = WISDOM, sonst STRENGTH, [4] Höchstwert oder 0). magic:
// Merker 31 der Geschossart (Zauber), sonst zählen RANGED und die Stufengrenze der Waffe (weapon_cap, Wort 21;
// base_ranged = RANGED der Stufe 1). foe: der Schütze steht in der Gegnerliste. Rüstung zählt nicht. 0, wenn der
// Satz keinen Grundschaden hat.
int shot_damage(const std::vector<int32_t>& rec, bool magic, const CharStats& shooter, bool foe, double roll,
                int base_ranged = 0, int weapon_cap = 0);
// Treffer eines Flächenzaubers (0x4958f0): Grundschaden [2], Merker [11], Stufe [0] gilt für alle Zaubernden.
int area_damage(const std::vector<int32_t>& rec, const CharStats& caster, double roll);
// Rüstung mindert jeden Treffer.
int apply_armour(int damage, const CharStats& defender);
// Element-Masken einer Figur: character_stats_p + 108 immun, + 112 heilt, + 116 mal 1,81, + 168 mal 0,22. Gesetzt von
// Skript 0 der Figur, den Raumskripten und den KI-Funktionen.
struct ElementMasks {
    uint32_t immune = 0, heal = 0, weak = 0, resist = 0;
};
constexpr uint32_t kElementFist = 0x80000;  // Nahkampf ohne Waffe
// Wirkung der Masken auf einen Treffer, belegt an der Exe (0x4bb3a0). element: Waffe Wort 4, Geschossart +0x40 oder
// damage.sct Wort 10. physical: Geschoss ohne Merker 31 der Geschossart (Pfeile, Wurfwaffen). special: Spezialangriff.
// Rückgabe: Schaden, negativ = heilt um so viel.
int element_damage(const ElementMasks& m, uint32_t element, int damage, bool physical, bool special);
// Strength a shield has left after a blow. It takes the whole blow, also the one that breaks it (0x4bb3a0).
int shield_left(int points, int damage);

// ---- Magie und Erholung (eigene Regeln) ----
// Handbuch S. 13: "magic energy slowly recharges"; S. 11: magische Gegenstände laden sich langsam auf; S. 8:
// Spezialangriffe laden sich auf. Lebenspunkte erholen sich nicht von selbst (Handbuch nennt nur Nahrung,
// Tränke und den Feenring, S. 11, 16).
constexpr double kMagicRegenPerSecond = 0.5;   // Magiepunkte je Sekunde bei WISDOM 0
constexpr double kMagicRegenPerWisdom = 0.02;  // plus je WISDOM-Punkt
constexpr double kHpRegenPerSecond = 0.0;
constexpr double kSpecialChargeSeconds = 30.0;  // Spezialangriff voll aufgeladen
double magic_regen(const CharStats& s);         // Punkte je Sekunde
int spell_cost(const SpellInfo& spell, int level, bool area);
// Nahrung und Heiltrank: ItemInfo::value_a (vermutet), höchstens bis zu den vollen Lebenspunkten.
int heal_amount(const ItemInfo& item);

// ---- Erfahrung und Aufstieg (eigene Regeln) ----
// Das Handbuch kennt keine Erfahrungspunkte der Helden; die Skripte setzen Stufen selbst (set_char_lvl, 266,
// siehe ScriptRefs::levels). Für Kugeln gilt S. 13: "the more it is used the quicker it becomes more powerful".
constexpr int kOrbUsesPerLevel[2] = {20, 60};  // Einsätze bis Stufe 2 und 3
constexpr int kXpPerEnemyLevel = 10;
int xp_for_kill(const CharStats& enemy);
int xp_for_level(int level);  // nötige Gesamterfahrung für diese Stufe (Stufe 1: 0)
// Werte einer Figur auf Stufe `level` (höchstens 16) aus ihren Grundwerten, belegt an der Exe (0x48bea0):
// hp_growth 0.42 Helden, 0.352 Gegner und Nebenfiguren, 0 = keine Steigerung.
CharStats stats_at_level(const CharStats& base, int level, float hp_growth);
int orb_level(int uses);  // 0 bis 2

// Übersicht für das Log (-gamedata rules).
std::vector<std::string> describe(const GameDatabase& db);

}  // namespace silver::rules

namespace silver {
std::vector<std::string> describe_rules(const GameDatabase& db);
}
