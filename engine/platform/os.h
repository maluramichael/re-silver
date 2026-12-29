#pragma once
// Grundtypen des Betriebssystems für Fenster, Eingabe und Ton. Unter Windows sind es die Win32-Typen (windows.h), auf
// macOS (SDL2 über anvil::sdl, engine/platform/window_sdl.cpp) kleine Gegenstücke mit denselben Namen und Werten: RECT
// und die VK_*-Codes stammen aus re/vk.h (anvil). So bleibt der Code der Ansichten und des Spiels für beide
// Plattformen derselbe; Plattformcode steht nur in window.cpp / window_sdl.cpp, audio_device_dsound.cpp /
// audio_device_sdl.cpp und den *_posix-Teilen von core/file und assets/game_data.
#ifdef _WIN32
#include <windows.h>
#else
#include <cstdint>

#include "re/vk.h"

using DWORD = uint32_t;
using BOOL = int;

using RECT = re::Rect;  // left, top, right, bottom

// Fensterstile, nur als Merker für planned_style() (SDL kennt keine Win32-Stile).
constexpr DWORD WS_OVERLAPPEDWINDOW = 0x00CF0000;
constexpr DWORD WS_POPUP = 0x80000000;

// Fensterkennung für Ton und Prüfungen. Unter SDL ein SDL_Window*.
using HWND = void*;

// Virtual-Key-Codes wie unter Windows: das Spiel indiziert gehaltene Tasten damit (Buchstaben und Ziffern sind ihre
// ASCII-Großbuchstaben). Die Werte kommen aus re/vk.h, anvil bildet die SDL-Tasten darauf ab (re::sdl::vk_from_key).
enum : int {
    VK_BACK = re::kVkBack,
    VK_TAB = re::kVkTab,
    VK_RETURN = re::kVkReturn,
    VK_SHIFT = re::kVkShift,
    VK_CONTROL = re::kVkControl,
    VK_MENU = re::kVkMenu,
    VK_ESCAPE = re::kVkEscape,
    VK_SPACE = re::kVkSpace,
    VK_PRIOR = re::kVkPrior,
    VK_NEXT = re::kVkNext,
    VK_END = re::kVkEnd,
    VK_HOME = re::kVkHome,
    VK_LEFT = re::kVkLeft,
    VK_UP = re::kVkUp,
    VK_RIGHT = re::kVkRight,
    VK_DOWN = re::kVkDown,
    VK_INSERT = re::kVkInsert,
    VK_DELETE = re::kVkDelete,
    VK_F1 = re::kVkF1,
    VK_F2 = re::kVkF2,
    VK_F3 = re::kVkF3,
    VK_F4 = re::kVkF4,
    VK_F5 = re::kVkF5,
    VK_F6 = re::kVkF6,
    VK_F7 = re::kVkF7,
    VK_F8 = re::kVkF8,
    VK_F9 = re::kVkF9,
    VK_F10 = re::kVkF10,
    VK_F11 = re::kVkF11,
    VK_F12 = re::kVkF12,
    VK_OEM_1 = re::kVkOem1,
    VK_OEM_PLUS = re::kVkOemPlus,
    VK_OEM_COMMA = re::kVkOemComma,
    VK_OEM_MINUS = re::kVkOemMinus,
    VK_OEM_PERIOD = re::kVkOemPeriod,
    VK_OEM_2 = re::kVkOem2,
    VK_OEM_3 = re::kVkOem3,
    VK_OEM_4 = re::kVkOem4,
    VK_OEM_5 = re::kVkOem5,
    VK_OEM_6 = re::kVkOem6,
    VK_OEM_7 = re::kVkOem7,
    // As in windows.h. anvil does not map the numeric keypad yet, so SDL never sends them.
    VK_NUMPAD0 = 0x60,
    VK_DECIMAL = 0x6E,
};
#endif
