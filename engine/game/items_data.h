#pragma once
#include <string>
#include <vector>

#include "core/vec3.h"

namespace silver {
class GameData;
}

namespace silver::game {

// Tabellen für Gegenstände, die nicht in der GameDatabase stehen (engine/gamedata), gelesen mit der VM wie dort
// (DataScript). Namen der Spielvariablen nach silver-sct docs/catalog/gamevars.md (nur gelesen).

// chars/door_key.sct, door_key_table_p: Sätze zu 10 Wörtern {Gebiet, Raum, Ausgang, Gegenstand, x, y, z, 0, 0,
// Merker} bis Gebiet = 0. Belegt: 20 Sätze, alle Gegenstände sind Schlüssel (56 bis 72) oder 99 (Zauberhorn) und
// stehen in item_table. Belegt an der Exe (0x4fe430, 0x4fe110): beim Start wird jede dieser Türen verschlossen; hat
// jemand aus der Gruppe den Gegenstand und Merker Bit 0, geht der Held auf den Klick nach x, y, z und schließt dort
// auf, der Gegenstand ist danach weg (0x4aa340). Merker 0 (Zauberhorn, rain/wiztower): das Raumskript schließt auf.
// Tests items_tables, items_key_opens_exit.
struct DoorKey {
    std::string zone, room;  // "gno", "screen3"
    int exit = -1;           // Ausgangsnummer im Raum (RoomExit::exit)
    int item = -1;
    Vec3 pos;
    int flag = 0;
    std::string room_name() const { return zone + "/" + room; }
};

// chars/items/weapons.sct, ammo_list_p: Paare {Name, Zeiger auf {Höchstwert, a, Menge je Fund, b}} bis 0.
// Belegt: Money 1000000, Arrows 105 (15 je Fund), Knives 50 (10), Axes 40 (10), Bombs 30 (5), Fire 100 (10).
// Vermutet: Höchstwerte der Munition der Gruppe und Menge je aufgehobenem Köcher oder Stapel.
struct AmmoKind {
    std::string name;  // ohne Leerzeichen am Ende ("Arrows")
    int max = 0;
    int a = 0;
    int per_pickup = 0;
    int b = 0;
};

struct ItemsData {
    std::vector<DoorKey> door_keys;
    std::vector<AmmoKind> ammo;
    std::vector<std::string> warnings;

    const DoorKey* door_key(const std::string& room, int exit) const;
    const AmmoKind* ammo_kind(const std::string& name) const;
};

ItemsData load_items_data(const GameData& data);

}  // namespace silver::game
