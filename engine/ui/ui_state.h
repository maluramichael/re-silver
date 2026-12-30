#pragma once
#include <array>
#include <string>
#include <vector>

// Zustand, den die Spiellogik an die Oberfläche gibt (nur Daten, keine Logik). Die Oberfläche liest ihn und
// antwortet mit Aktionen (hud.h, pie_menu.h, inventory.h); sie ändert ihn nicht.
namespace silver::ui {

// Bild aus einem Spriteblatt der Oberfläche, z. B. {"p_main", 17} (Kurzschwert) oder {"c_weapon", 3}.
struct Icon {
    std::string sheet;
    int frame = -1;
    bool valid() const { return !sheet.empty() && frame >= 0; }
};

// Ein Held der Gruppe (bis zu drei, Handbuch S. 15).
struct HeroView {
    std::string name;
    int portrait = -1;               // Bild in c_ports.spr (c_gports.spr: graue Fassung der ersten 7)
    int hp = 0, hp_max = 1;          // Lebenspunkte
    int mp = 0, mp_max = 1;          // Zauberpunkte
    int shield = 0, shield_max = 0;  // Schildstärke, 0 = kein Schild
    bool selected = false;           // ausgewählt (blauer Rahmen)
    bool primary = false;            // direkt gesteuert (grüner Rahmen)
    int effect = -1;                 // Bild in c_spells.spr über dem Porträt (Zauberwirkung), -1 keins
    int shots = -1;                  // Schüsse, die er selbst abgeben darf (F5 bis F8), -1 unbegrenzt
    int orb = -1;                    // ausgerüstete Kugel (Index in kOrbSheets), -1 keine
    // Werte für das Inventarfenster (Beschriftungen aus global.eng)
    int level = 1, strength = 0, dexterity = 0, ranged_skill = 0, constitution = 0, wisdom = 0, armour = 0;
};

// Gegenstand in einem Untermenü des Kreismenüs.
struct ItemView {
    int id = 0;  // Kennung der Spiellogik, kommt in der Aktion zurück
    Icon icon;
    std::string name_key;      // Name in global.eng (z. B. "B_SWORD"), leer = keiner
    int count = -1;            // Zahl unten rechts, -1 keine
    int charge = -1;           // Ladung als Ring um das Bild (piepower.spr), -1 keine
    int charge_max = 100;      // volle Ladung
    int glow = -1;             // Kugel: Farbe des Scheins (Wort 23, verschiebt den Palettenindex), -1 keiner
    bool shows_shots = false;  // Fernwaffe oder Kugel: ausgerüstet zeigt sie HeroView::shots
    bool available = true;     // der gezeigte Held kann ihn benutzen, sonst gerastert
    int level = 0;             // Stufe einer Kugel 1 bis 3 (Handbuch S. 13), 0 keine
    bool equipped = false;     // grüner Edelstein
    // Inventar: Spalte 0 bis 9 (-1 nicht dort) und Platz darin; Zeile unter dem Namen beim Überfahren
    // ("STUFE 2", "+20": info_key leer).
    int column = -1, slot = 0;  // slot is also the place in the ring menu
    std::string info_key;
    int info_value = 0;
    int info_damage = 0;  // melee weapon: "DAMAGE 7" in the same line, after "LEVEL 2" if there is one, 0 none
};

// Die acht Untermenüs (Handbuch S. 11 und 12). Reihenfolge = Lage im Kreis im Uhrzeigersinn ab oben (belegt, Exe
// 0x4f3fc0).
enum class PieCategory : int { Food, MagicOrbs, Ranged, MagicItems, Backpack, Shields, HandWeapons, Specials };
constexpr int kPieCategories = 8;
constexpr int kInventoryColumns = 10;  // Spalten des Inventarfensters
// Untermenüs im Rucksack (Handbuch S. 12): Inventar, Tränke, Schlüssel, dazu fünf Plätze für Story-Gegenstände.
enum class BackpackEntry : int { Inventory, Potions, Keys };

struct PartyView {
    std::vector<HeroView> heroes;
    int current = 0;  // Held, dessen Ausrüstung das Kreismenü zeigt
    // The hero `current` is transformed (exe 0x10000000): the ring menu opens only food, backpack and inventory.
    bool food_only = false;
    std::array<std::vector<ItemView>, kPieCategories> items;
    std::vector<ItemView> potions, keys, story;  // Rucksack
    std::vector<ItemView> inventory;             // alles, was die Gruppe trägt (Inventarfenster)
    int gold = 0, arrows = 0, fire_arrows = 0;
    bool map = false;            // Weltkarte frei: Kartensymbol im Inventar
    bool energy_bars = true;     // Optionen: Energieanzeige immer (oder nur im Kampf und dann von der Logik gesetzt)
    bool dispersal = false;      // Streumodus: weiße Kette zwischen den Porträts (Handbuch S. 9)
    Icon picked_up;              // zuletzt aufgehobener Gegenstand oben rechts (Handbuch S. 9)
    std::string picked_up_name;  // sein Name darunter (Windows-1252)
    bool special_ready = false;  // Spezialangriff geladen: Symbol oben rechts (Handbuch S. 8)
};

}  // namespace silver::ui
