#pragma once
#include <map>
#include <string>
#include <vector>

namespace silver {

// Dateien von Mods, die gleichnamige Spieldateien überlagern (docs/modding.md): Schlüssel ist der Pfad relativ zum
// Spielordner in Kleinbuchstaben mit '/' ("silver/levels/gno/boilarea/boilarea.pak", "fixed.pal"), Wert der volle
// Pfad der Mod-Datei. Gebaut von mods::ModSet (engine/mods), hier nur gelesen.
using FileOverlay = std::map<std::string, std::string>;

// Kleinschreibung und '/' als Trenner: so schlägt GameData einen Pfad im Overlay nach.
std::string overlay_key(const std::string& rel_to_root);

// Spielverzeichnis einer installierten Fassung: enthält silver/ (chars, levels, sprites, intro, ...) und
// fixed.pal, options.pal (GOG 1.23, belegt). Windows unterscheidet keine Groß-/Kleinschreibung, die Dateien
// heißen meist klein (chars/anims, levels/gno/boilarea/boilarea.pak).
class GameData {
public:
    explicit GameData(std::string root);

    const std::string& root() const { return root_; }
    // Mod-Dateien, die Dateien des Spiels ersetzen. Einmal vor dem ersten Lesen setzen (app/game_shell.cpp); leer
    // (Vorgabe) heißt: nur das Spielverzeichnis, das Verhalten ohne Mods bleibt bit-gleich. Der Spielordner selbst
    // wird nie geschrieben.
    void set_overlay(FileOverlay overlay) { overlay_ = std::move(overlay); }
    const FileOverlay& overlay() const { return overlay_; }
    // Pfad relativ zu <root>/silver, z. B. "levels/menu.raw". Mit Overlay die Datei des Mods, die diesen Pfad ersetzt
    // (nur Dateien: Ordner kommen immer aus dem Spielverzeichnis, Räume kennt das Overlay nur über ihre Dateien).
    std::string path(const std::string& rel) const;
    // Pfad relativ zu <root> (fixed.pal, options.pal), mit Overlay wie path.
    std::string root_path(const std::string& rel) const;
    // Raumarchiv eines Raums "gebiet/raum" → <root>/silver/levels/gebiet/raum/raum.pak. Fehlt es, das erste PAK
    // des Ordners (rain/scaledn1 hat nur rep1.pak, belegt).
    std::string room_pak(const std::string& room) const;
    // Alle PAK eines Raumordners, sortiert. 26 Ordner haben neben <raum>.pak weitere (rep1.pak, bei
    // verdante/dockside auch rep2/rep3; vermutet: andere Zustände des Raums), Test test_navigation.
    std::vector<std::string> room_paks(const std::string& room) const;
    // Raumarchiv einer Raumvariante: 0 = room_pak(room), n > 0 = levels/gebiet/raum/rep<n>.pak (Raumfeld +4, Wort 1
    // des Raumsatzes in levels.sct; belegt: alle 38 Werte n > 0 aus den Skripten treffen ein vorhandenes rep<n>.pak,
    // docs/module-funktionen.md). Fehlt rep<n>.pak, das Hauptarchiv.
    // Gibt es rep<variant>.pak im Raumordner (variant > 0)? Dann ist es die Variante, auch wenn der Raum sonst keine
    // PAK hat.
    bool has_variant(const std::string& room, int variant) const;
    std::string variant_pak_path(const std::string& room, int variant) const;
    std::string room_variant_pak(const std::string& room, int variant) const;
    // Palette der Oberfläche (Sprites), <root>/fixed.pal.
    std::string fixed_palette() const;

    // Alle Dateien unter <root>/silver mit dieser Endung (ohne Punkt, Groß/klein egal), sortiert.
    std::vector<std::string> find(const std::string& extension) const;

private:
    std::string root_;
    FileOverlay overlay_;
};

// Alle Räume "gebiet/raum", zu denen es ein PAK gibt, sortiert, jeder Ordner einmal (280 bei GOG 1.23).
std::vector<std::string> list_rooms(const GameData& data);

}  // namespace silver
