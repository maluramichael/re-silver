#pragma once
// Grundtypen des Betriebssystems für Fenster, Eingabe und Ton. Unter Windows sind es die Win32-Typen (windows.h), auf
// macOS (SDL2, engine/platform/window_sdl.cpp) kleine Gegenstücke mit denselben Namen und Werten. So bleibt der Code
// der Ansichten und des Spiels für beide Plattformen derselbe; Plattformcode steht nur in window.cpp / window_sdl.cpp,
// audio_device_dsound.cpp / audio_device_sdl.cpp und den *_posix-Teilen von core/file und assets/game_data.
#ifdef _WIN32
#include <windows.h>
#else
#include <cstdint>

using DWORD = uint32_t;
using BOOL = int;

struct RECT {
    long left, top, right, bottom;
};

// Fensterstile, nur als Merker für planned_style() (SDL kennt keine Win32-Stile).
constexpr DWORD WS_OVERLAPPEDWINDOW = 0x00CF0000;
constexpr DWORD WS_POPUP = 0x80000000;

// Fensterkennung für Ton und Prüfungen. Unter SDL ein SDL_Window*.
using HWND = void*;

// Virtual-Key-Codes wie unter Windows: das Spiel indiziert gehaltene Tasten damit (Buchstaben und Ziffern sind ihre
// ASCII-Großbuchstaben). window_sdl.cpp bildet die SDL-Tasten darauf ab (Test: tests/test_keymap.cpp).
enum : int {
    VK_BACK = 0x08,
    VK_TAB = 0x09,
    VK_RETURN = 0x0D,
    VK_SHIFT = 0x10,
    VK_CONTROL = 0x11,
    VK_MENU = 0x12,
    VK_ESCAPE = 0x1B,
    VK_SPACE = 0x20,
    VK_PRIOR = 0x21,
    VK_NEXT = 0x22,
    VK_END = 0x23,
    VK_HOME = 0x24,
    VK_LEFT = 0x25,
    VK_UP = 0x26,
    VK_RIGHT = 0x27,
    VK_DOWN = 0x28,
    VK_INSERT = 0x2D,
    VK_DELETE = 0x2E,
    VK_F1 = 0x70,
    VK_F2 = 0x71,
    VK_F3 = 0x72,
    VK_F4 = 0x73,
    VK_F5 = 0x74,
    VK_F6 = 0x75,
    VK_F7 = 0x76,
    VK_F8 = 0x77,
    VK_F9 = 0x78,
    VK_F10 = 0x79,
    VK_F11 = 0x7A,
    VK_F12 = 0x7B,
    VK_OEM_1 = 0xBA,
    VK_OEM_PLUS = 0xBB,
    VK_OEM_COMMA = 0xBC,
    VK_OEM_MINUS = 0xBD,
    VK_OEM_PERIOD = 0xBE,
    VK_OEM_2 = 0xBF,
    VK_OEM_3 = 0xC0,
    VK_OEM_4 = 0xDB,
    VK_OEM_5 = 0xDC,
    VK_OEM_6 = 0xDD,
    VK_OEM_7 = 0xDE,
};
#endif
