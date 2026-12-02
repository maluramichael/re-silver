#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/script.h"
#include "world/exits.h"
#include "world/navigation.h"
#include "world/room_walk.h"

namespace silver {
class GameData;
}

namespace silver::game {

// Ein geladener Raum für die Logik: Archiv, Raumdaten, Laufnetz, Ausgänge, Raumskript. Ohne Fenster, ohne
// Zeichnen (die Darstellung lädt sich ihr eigenes Archiv, weil sie den Hintergrund für Raumanimationen ändert).
// Alles liegt hinter einem unique_ptr und wird nicht kopiert: RoomData zeigt in pak.unpacked.
struct Room {
    std::string name;    // "gebiet/raum" (Ordnernamen)
    std::string zone;    // "gebiet"
    std::vector<uint8_t> pak_file;
    RoomPak pak;
    RoomData data;
    RoomWalkData walk;
    NavMesh mesh;
    CameraProjection projection;
    std::vector<RoomExit> exits;
    int width = 0, height = 0;  // Hintergrund in Pixeln
    bool has_script = false;
    std::vector<uint8_t> script_file;
    ScriptFile script;

    // Ausgang mit dieser Nummer (erste Türfläche), nullptr wenn keiner.
    const RoomExit* exit(int number) const;
};

// Lädt levels/<gebiet>/<raum>/ (PAK über GameData::room_pak, Skript <raum>.sct falls vorhanden). Wirft bei Fehlern.
std::unique_ptr<Room> load_room(const GameData& data, const LevelTable& levels, const std::string& name);

}  // namespace silver::game
