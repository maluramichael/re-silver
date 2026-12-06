#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/room_data.h"
#include "world/room_walk.h"

namespace silver {

class GameData;
struct ScriptFile;

// Gebiets- und Raumtabelle aus levels/levels.sct (Meilenstein 2/4: Ausgänge und Raumwechsel).
// Der Datenabschnitt von levels.sct enthält eine Gebietstabelle zu 4 Wörtern je Gebiet (Zeiger auf den Namen,
// Zeiger auf die Raumtabelle, 0, 0; Ende mit 0) und je Gebiet eine Raumtabelle zu 16 Wörtern je Raum (Zeiger auf
// den Namen, 15 Wörter, Ende mit 0). Skript 0 legt die Gebietstabelle in die Spielvariable, die silver-sct
// level_scene_names_pp nennt. Belegt: 13 Gebiete (ATRO bis OUTRO), die Reihenfolge stimmt mit silver-sct
// docs/catalog/levels.md überein, und Byte 0/1 der Türflächen treffen damit existierende Räume (Test).
// Die übrigen 15 Wörter je Raum sind offen (meist 0, 1, 0, ...).
struct LevelRoom {
    std::string name;    // wie in der Tabelle (z. B. "BOILAREA", "H_CampTp")
    std::string folder;  // Kleinbuchstaben, Ordnername unter levels/<gebiet>/
    uint32_t words[15] = {};
};

struct LevelZone {
    std::string name;    // z. B. "GNO"
    std::string folder;  // Kleinbuchstaben
    std::vector<LevelRoom> rooms;
};

struct LevelTable {
    std::vector<LevelZone> zones;

    // "gebiet/raum" (Ordnernamen) zu Gebiets- und Raumindex; false, wenn nicht in der Tabelle.
    bool find(const std::string& room_path, int& zone, int& room) const;
    // Gebiets- und Raumindex zu "gebiet/raum"; leer, wenn außerhalb.
    std::string room_path(int zone, int room) const;
};

LevelTable parse_level_table(const ScriptFile& levels_sct);
LevelTable load_level_table(const GameData& data);  // levels/levels.sct

// Ausgang eines Raums: eine Türfläche (Flag-Low-Byte 3) mit Ziel und zugehörigem Türsatz (world/room_walk.h).
// Mehrere Türflächen können dieselbe Ausgangsnummer tragen (breite Ausgänge, z. B. haven/h_campbt).
struct RoomExit {
    int exit = 0;                 // Ausgangsnummer im Raum (Byte 3 untere 4 Bit)
    int record = 0;               // Türsatz (Byte 3 obere 4 Bit), -1 wenn außerhalb der gespeicherten Sätze
    uint32_t face = 0;            // Türfläche
    int target_zone = 0, target_room = 0, target_exit = 0;
    std::string target;           // "gebiet/raum", leer, wenn der Zielraum nicht in levels.sct steht
    std::vector<Vec3> polygon;    // Türfläche in Weltkoordinaten
    Vec3 center;                  // Mitte der Türfläche
    Vec3 walk_to;                 // Punkt zum Hinlaufen: Mitte der Schwelle aus dem Türsatz (sonst Flächenmitte)
    Vec3 beyond;                  // Punkt B des Türsatzes jenseits der Schwelle, Ziel von 43 (sonst walk_to)
};

std::vector<RoomExit> room_exits(const RoomGeometry& g, const RoomWalkData& w, const LevelTable& levels);

// Ankunft in einem Raum durch dessen Ausgang exit_number (= RoomExit::target_exit des Herkunftsraums):
// start ist der Punkt jenseits der Schwelle (Türsatz Punkt B), arrive der Punkt im Raum (Türsatz Punkt C).
// Vermutet: die Figur erscheint bei start und läuft nach arrive (docs/module-navigation.md). false, wenn der
// Raum keinen Ausgang mit dieser Nummer und Türsatz hat.
struct Arrival {
    Vec3 start;
    Vec3 arrive;
    Vec3 facing;                  // Blickrichtung beim Ankommen: waagrecht von start nach arrive
    int record = -1;
};
bool find_arrival(const RoomWalkData& w, int exit_number, Arrival& out);

}  // namespace silver
