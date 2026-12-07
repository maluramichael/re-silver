#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"

namespace silver::game {

// Zustand der Gegenstände eines Spielstands (docs/module-gegenstaende.md): wer trägt was, was ist ausgerüstet,
// was liegt in welchem Raum, Gold, Munition, aufgeschlossene Türen. Reine Daten, ohne Verweis auf Spieldaten oder
// Figuren, damit der Spielstand (engine/game/savegame, Baustein Spielablauf) ihn mit write/read einbinden kann.

// Wo ein Gegenstand ist.
enum class ItemPlace : uint8_t {
    Hero,    // im Rucksack eines Helden (owner = Ordnername der Figur, "david")
    Actor,   // bei einer anderen Figur im Raum (Händler, Gegner, Truhe; actor = Kennung der Figur, room = Raum)
    Ground,  // liegt im Raum `room` an `pos`
    Gone,    // verbraucht oder vom Skript entfernt (bleibt, damit Skriptkennungen nicht wiederverwendet werden)
};

// Ausrüstungsplätze eines Helden (Handbuch S. 10 bis 12: Handwaffe, Fernwaffe, Kugel, magischer Gegenstand, Schild,
// Spezial). Eigene Gliederung nach den Untermenüs des Kreismenüs.
enum class EquipSlot : uint8_t { Weapon, Ranged, Orb, Magic, Shield, Special, Count };
constexpr int kEquipSlots = int(EquipSlot::Count);

struct ItemInstance {
    int32_t uid = 0;  // Kennung für die Skripte (ItemSystem::kItemBase + n), nie 0
    int type = -1;    // Gegenstandsnummer = Index in item_table (weapons.sct)
    int count = 1;    // Stapel (Nahrung, Tränke) oder Goldmenge
    ItemPlace place = ItemPlace::Gone;
    std::string owner;  // Hero: Ordner des Helden
    int32_t actor = 0;  // Actor: Kennung der Figur
    std::string room;   // Ground, Actor: "gebiet/raum"
    Vec3 pos;           // Ground
    // 155: schwebt noch so viele Takte nach move_to (nicht im Spielstand: nur in Zwischenszenen)
    Vec3 move_to;
    int move_ticks = 0;
    bool equipped = false;  // Hero/Actor: ausgerüstet
    bool keep = false;      // Actor: fällt beim Tod nicht (Fallmerker fehlt, add_item_to_char drittes Argument Bit 0)
    int charge = 100;       // Ladung 0 bis 100 (magische Gegenstände, Spezial; Handbuch S. 11, 12)
    int level = 1;          // Stufe einer Kugel 1 bis 3 (Handbuch S. 13)
    int uses = 0;           // Einsätze einer Kugel (rules::orb_level)
    int strength = -1;      // Schild: verbleibende Stärke (-1 = voll, Wert aus der Tabelle)
    int32_t flags = 0;      // Rohwert des Mengenarguments (niederes Halbwort, 0x0201 bei Gold, offen)
};

// Zeitlich begrenzte Wirkung eines Tranks (Stärke, Schutz, Unverwundbarkeit; Dauer aus Wort 21, vermutet).
struct PotionEffect {
    std::string hero;
    int type = -1;  // Gegenstandsnummer des Tranks
    int64_t until_tick = 0;
};

struct ItemsState {
    static constexpr uint32_t kMagic = 0x4d455449;  // "ITEM"
    static constexpr uint32_t kVersion = 2;         // 2: stored (104/125); Fassung 1 bleibt lesbar

    std::vector<ItemInstance> items;
    int32_t next_uid = 1;
    int gold = 0;
    std::map<std::string, int> ammo;    // Munition der Gruppe nach ammo_list_p ("Arrows", "Knives", ...)
    std::set<std::string> unlocked;     // aufgeschlossene Türen "gebiet/raum#ausgang"
    std::set<std::string> taken;        // im Raum aufgehobene Gegenstände "gebiet/raum#typ#x,y,z": legt ein
                                        // Skript ihn beim nächsten Betreten wieder hin, bleibt er weg (eigene Regel)
    std::map<std::string, int> active;  // Held -> zuletzt gezogene Waffenart (EquipSlot Weapon/Ranged/Orb)
    std::vector<PotionEffect> effects;
    int picked_up = -1;                              // zuletzt aufgehobener Gegenstand (Handbuch S. 9: oben rechts)
    int64_t picked_up_until = 0;                     // bis zu diesem Takt anzeigen
    std::map<int32_t, std::vector<int32_t>> stored;  // 104/125: Figur -> gemerkte angelegte Gegenstände (uid)

    ItemInstance* find(int32_t uid);
    const ItemInstance* find(int32_t uid) const;

    // Binärform: Kennung, Fassung, dann alle Felder in fester Reihenfolge (little-endian). read wirft bei
    // falscher Kennung oder Fassung oder zu kurzen Daten.
    void write(std::vector<uint8_t>& out) const;
    static ItemsState read(ByteView in);
    // Prüfsumme über alle Felder (Determinismus, Tests).
    uint64_t hash() const;
};

bool operator==(const ItemsState& a, const ItemsState& b);
inline bool operator!=(const ItemsState& a, const ItemsState& b) {
    return !(a == b);
}

}  // namespace silver::game
