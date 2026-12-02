#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/room_data.h"
#include "assets/room_pak.h"

namespace silver {

class GameData;
class Surface;
class Window;

// Raumansicht für Meilenstein 2: Hintergrund mit Scrollen, darüber auf Wunsch die Raumdaten aus den Abschnitten
// 3 bis 6 (docs/module-room.md):
//   Geometrie   Flächen aus Abschnitt 4, mit der Kamera aus Abschnitt 5 projiziert, als Drahtgitter
//               (Bodenflächen grün, übrige gelb)
//   Verdeckung  Tiefe aus Abschnitt 3 als Färbung: nah rot, fern blau; violett = vor allen Lagen der Kachel
// Tasten: Pfeile verschieben den Ausschnitt großer Räume, Tab schaltet die Überlagerung weiter.
class RoomView {
public:
    enum Overlay : int { kNone = 0, kGeometry = 1, kOcclusion = 2, kBoth = 3 };

    explicit RoomView(const GameData& data) : data_(data) {}

    // Lädt "gebiet/raum"; wirft bei Fehlern, die alte Ansicht bleibt dann stehen.
    void load(const std::string& room);
    const std::string& room() const { return room_; }
    bool loaded() const { return !room_.empty(); }

    void set_overlay(int overlay) { overlay_ = overlay & kBoth; }
    void set_scroll(int x, int y);
    // Liest Pfeiltasten und Tab. true, wenn sich das Bild geändert hat.
    bool update(const Window& win, int view_w, int view_h);
    void draw(Surface& s) const;

private:
    const GameData& data_;
    std::string room_;
    std::vector<uint8_t> file_;
    RoomPak pak_;
    RoomData room_data_;
    std::vector<float> depth_;  // Tiefe aus Abschnitt 3 je Hintergrundpixel (RoomOcclusion::depth_estimate)
    float depth_min_ = 0, depth_max_ = 1;
    int scroll_x_ = 0, scroll_y_ = 0;
    int overlay_ = kNone;
    bool tab_held_ = false;
    int view_w_ = 640, view_h_ = 480;
};

// Zeichnet die Überlagerung allein (ohne Hintergrund) auf s; Ursprung des Hintergrunds bei (-scroll_x, -scroll_y).
void draw_room_overlay(Surface& s, const RoomPak& pak, const RoomData& rd, const std::vector<float>& depth,
                       float depth_min, float depth_max, int scroll_x, int scroll_y, int overlay);

}  // namespace silver
