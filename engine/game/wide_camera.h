#pragma once
// Breitbild für die Aufnahme (app/showcase.cpp): ein 16:9-Ausschnitt nur zum Zeichnen. Das Sichtfenster der Logik
// bleibt 640x480 (Takte und Zustand wie im Test). 179 Räume haben nur 640x480 Hintergrund (README), dort zeigt der
// Ausschnitt 640x360 und folgt senkrecht dem Helden, größere Räume zeigen mehr Breite (bis 853x480). Nie Ränder.
#include <algorithm>

namespace silver::game {

struct WideView {
    int width, height;
};

// Größtes 16:9-Rechteck, das in den Raum passt, höchstens 853x480.
inline WideView wide_view(int room_w, int room_h) {
    const int w = std::min(854, room_w), h = std::min(480, room_h);
    return w * 9 > h * 16 ? WideView{h * 16 / 9, h} : WideView{w, w * 9 / 16};
}

// Spielen im Breitbild (Karte #3299): Höhe immer 480, Breite so weit der Hintergrund reicht, höchstens max_w. Räume
// mit 640 Breite bleiben 4:3, das Fenster füllt die Ränder.
inline int play_view_width(int room_w, int max_w) {
    return std::max(640, std::min(max_w, room_w));
}

// Waagrecht: Mitte wie das Original-Bild (scroll_x + 320), am Raumrand angehalten.
inline int wide_scroll_x(int scroll_x, int room_w, int view_w) {
    return std::max(0, std::min(scroll_x + 320 - view_w / 2, room_w - view_w));
}

// Senkrecht: die Füße des Helden bei 62 % der Höhe, aber nie außerhalb dessen, was das Original gerade zeigt (480
// Zeilen ab scroll_y). Ohne Held im Bild (feet_y außerhalb): dessen Mitte.
inline int wide_scroll_y(int scroll_y, int room_h, int view_h, float feet_y) {
    const bool seen = feet_y >= float(scroll_y) && feet_y < float(scroll_y + 480);
    const int want = seen ? int(feet_y) - view_h * 62 / 100 : scroll_y + (480 - view_h) / 2;
    const int y = std::max(scroll_y, std::min(want, scroll_y + 480 - view_h));
    return std::max(0, std::min(y, room_h - view_h));
}

}  // namespace silver::game
