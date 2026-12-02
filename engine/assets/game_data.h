#pragma once
#include <string>
#include <vector>

namespace silver {

// Spielverzeichnis einer installierten Fassung: enthält silver/ (chars, levels, sprites, intro, ...) und
// fixed.pal, options.pal (GOG 1.23, belegt). Windows unterscheidet keine Groß-/Kleinschreibung, die Dateien
// heißen meist klein (chars/anims, levels/gno/boilarea/boilarea.pak).
class GameData {
public:
    explicit GameData(std::string root);

    const std::string& root() const { return root_; }
    // Pfad relativ zu <root>/silver, z. B. "levels/menu.raw".
    std::string path(const std::string& rel) const;
    // Raumarchiv eines Raums "gebiet/raum" → <root>/silver/levels/gebiet/raum/raum.pak.
    std::string room_pak(const std::string& room) const;
    // Palette der Oberfläche (Sprites), <root>/fixed.pal.
    std::string fixed_palette() const;

    // Alle Dateien unter <root>/silver mit dieser Endung (ohne Punkt, Groß/klein egal), sortiert.
    std::vector<std::string> find(const std::string& extension) const;

private:
    std::string root_;
};

// Alle Räume "gebiet/raum", zu denen es ein PAK gibt.
std::vector<std::string> list_rooms(const GameData& data);

}  // namespace silver
