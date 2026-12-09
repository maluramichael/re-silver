#pragma once
// SDL-Taste (SDL_Keycode, layoutabhängig wie die Virtual-Key-Codes unter Windows) auf den Virtual-Key-Code, den das
// Spiel für gehaltene Tasten nutzt (engine/game/input.h: key_down[256]). Buchstaben und Ziffern sind ASCII-Großbuchstaben
// bzw. Ziffern. 0: Taste ohne Entsprechung (wird ignoriert). Nur macOS (SDL).
namespace silver {

int vk_from_sdl_key(int sdl_keycode);

}  // namespace silver
