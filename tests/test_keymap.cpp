// macOS: SDL-Tasten auf die Virtual-Key-Codes des Spiels (engine/platform/sdl_keymap.h). Das Spiel indiziert gehaltene
// Tasten damit (WASD, Rückfragen im Menü, Namen tippen); eine falsche Zeile fiele sonst erst im Spiel auf.
#include <SDL.h>

#include "check.h"
#include "platform/os.h"
#include "platform/sdl_keymap.h"

using namespace silver;
using silver::test::check;

SILVER_TEST(keymap_sdl_to_virtual_key) {
    check(vk_from_sdl_key(SDLK_w) == 'W' && vk_from_sdl_key(SDLK_a) == 'A' && vk_from_sdl_key(SDLK_z) == 'Z',
          "Buchstaben sind ASCII-Großbuchstaben");
    check(vk_from_sdl_key(SDLK_0) == '0' && vk_from_sdl_key(SDLK_9) == '9', "Ziffern sind ASCII");
    check(vk_from_sdl_key(SDLK_RETURN) == VK_RETURN && vk_from_sdl_key(SDLK_KP_ENTER) == VK_RETURN, "Enter");
    check(vk_from_sdl_key(SDLK_ESCAPE) == VK_ESCAPE && vk_from_sdl_key(SDLK_TAB) == VK_TAB &&
              vk_from_sdl_key(SDLK_SPACE) == VK_SPACE,
          "Esc, Tab, Leertaste");
    check(vk_from_sdl_key(SDLK_LEFT) == VK_LEFT && vk_from_sdl_key(SDLK_UP) == VK_UP &&
              vk_from_sdl_key(SDLK_RIGHT) == VK_RIGHT && vk_from_sdl_key(SDLK_DOWN) == VK_DOWN,
          "Pfeile");
    check(vk_from_sdl_key(SDLK_PAGEUP) == VK_PRIOR && vk_from_sdl_key(SDLK_PAGEDOWN) == VK_NEXT, "Bild auf und ab");
    check(vk_from_sdl_key(SDLK_LSHIFT) == VK_SHIFT && vk_from_sdl_key(SDLK_RSHIFT) == VK_SHIFT &&
              vk_from_sdl_key(SDLK_LCTRL) == VK_CONTROL && vk_from_sdl_key(SDLK_RALT) == VK_MENU,
          "Umschalt, Strg, Alt links und rechts");
    check(vk_from_sdl_key(SDLK_F1) == VK_F1 && vk_from_sdl_key(SDLK_F10) == VK_F10 && vk_from_sdl_key(SDLK_F12) == VK_F12,
          "Funktionstasten (F10 öffnet das interne Menü)");
    check(vk_from_sdl_key(SDLK_COMMA) == VK_OEM_COMMA && vk_from_sdl_key(SDLK_MINUS) == VK_OEM_MINUS &&
              vk_from_sdl_key(SDLK_PERIOD) == VK_OEM_PERIOD && vk_from_sdl_key(SDLK_QUOTE) == VK_OEM_7,
          "Satzzeichen für Namen");
    check(vk_from_sdl_key(SDLK_CAPSLOCK) == 0 && vk_from_sdl_key(SDLK_LGUI) == 0, "unbekannte Taste ergibt 0");
}
