#pragma once
#include <cstdint>

namespace silver::ui {

// Rechteck in Bildschirmpixeln (640x480, docs/module-oberflaeche.md). Rechter und unterer Rand gehören nicht dazu.
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;

    bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
};

// Eingabe eines Takts, unabhängig vom Fenster (die Oberfläche kennt kein Win32). Die Ansicht in app/ füllt sie
// aus platform/window; Tests füllen sie von Hand. Mausposition in Bildschirmpixeln der Oberfläche.
struct UiInput {
    int mouse_x = 0, mouse_y = 0;
    bool left_down = false, right_down = false;
    bool left_pressed = false, right_pressed = false;    // in diesem Takt gedrückt
    bool left_released = false, right_released = false;  // in diesem Takt losgelassen
    // Tasten, die in diesem Takt gedrückt wurden (Virtual-Key-Codes, gleiche Werte wie Win32, ohne Win32-Kopf).
    bool key_pressed[256] = {};
    double time = 0;  // Sekunden seit Start, für Animationen

    bool key(int vk) const { return key_pressed[vk & 0xff]; }
};

// Virtual-Key-Codes, die die Oberfläche braucht (Werte wie in winuser.h).
enum Key : int {
    kKeyBack = 0x08,
    kKeyTab = 0x09,
    kKeyReturn = 0x0d,
    kKeyEscape = 0x1b,
    kKeySpace = 0x20,
    kKeyPrior = 0x21,
    kKeyNext = 0x22,
    kKeyLeft = 0x25,
    kKeyUp = 0x26,
    kKeyRight = 0x27,
    kKeyDown = 0x28,
    kKeyDelete = 0x2e,
    kKeyM = 0x4d
};

}  // namespace silver::ui
