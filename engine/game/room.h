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

// Klickfläche eines Raums (Flag-Low-Byte 4, Byte 1 = Art): in allen Räumen, deren Skript global_zone_type mit n
// vergleicht, gibt es eine solche Fläche mit Art n (Test story_zones; gno/teleroom, rain/wizard, ... Art 18).
// Ein Klick darauf setzt global_zone_type (vermutet, game/story.h).
struct RoomZone {
    int type = 0;
    std::vector<Vec3> polygon;
    Vec3 center;
};

// Zielfläche für Geschosse (Art 18 bis 25), die die Strecke from -> to zuerst durchstößt, nullptr ohne (belegt: Exe
// 0x492930 und 0x4952e0 schreiben ihre Art nach global_collision_type). `at` ist der Durchstoßpunkt.
const RoomZone* strike_zone(const std::vector<RoomZone>& zones, const Vec3& from, const Vec3& to, Vec3* at = nullptr);

// Ein geladener Raum für die Logik: Archiv, Raumdaten, Laufnetz, Ausgänge, Raumskript. Ohne Fenster, ohne
// Zeichnen (die Darstellung lädt sich ihr eigenes Archiv, weil sie den Hintergrund für Raumanimationen ändert).
// Alles liegt hinter einem unique_ptr und wird nicht kopiert: RoomData zeigt in pak.unpacked.
struct Room {
    std::string name;  // "gebiet/raum" (Ordnernamen)
    std::string zone;  // "gebiet"
    int variant = 0;   // Raumvariante: 0 <raum>.pak, n rep<n>.pak (Raumfeld +4 beim Betreten, docs/module-handlung.md)
    std::string pak_path;  // geladenes Archiv
    std::vector<uint8_t> pak_file;
    RoomPak pak;
    RoomData data;
    RoomWalkData walk;
    NavMesh mesh;
    CameraProjection projection;
    std::vector<RoomExit> exits;
    std::vector<RoomZone> zones;
    int width = 0, height = 0;  // Hintergrund in Pixeln
    bool has_script = false;
    std::vector<uint8_t> script_file;
    ScriptFile script;

    // Ausgang mit dieser Nummer (erste Türfläche), nullptr wenn keiner.
    const RoomExit* exit(int number) const;
};

// Lädt levels/<gebiet>/<raum>/ (PAK über GameData::room_variant_pak, Skript <raum>.sct falls vorhanden). Das Skript
// ist für alle Varianten dasselbe (es gibt nur <raum>.sct). Wirft bei Fehlern.
std::unique_ptr<Room> load_room(const GameData& data, const LevelTable& levels, const std::string& name,
                                int variant = 0);

}  // namespace silver::game
