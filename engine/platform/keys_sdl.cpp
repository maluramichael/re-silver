#include "platform/keys_sdl.h"

#include <SDL.h>

#include <algorithm>
#include <iterator>

#include "platform/os.h"
#include "re/sdl/keymap.h"

namespace silver {
namespace {

bool letter_or_digit(int vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9');
}

int vk_from_place(int scancode) {
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) return 'A' + (scancode - SDL_SCANCODE_A);
    switch (scancode) {
        case SDL_SCANCODE_SEMICOLON:
            return VK_OEM_1;
        case SDL_SCANCODE_EQUALS:
            return VK_OEM_PLUS;
        case SDL_SCANCODE_COMMA:
            return VK_OEM_COMMA;
        case SDL_SCANCODE_MINUS:
            return VK_OEM_MINUS;
        case SDL_SCANCODE_PERIOD:
            return VK_OEM_PERIOD;
        case SDL_SCANCODE_SLASH:
            return VK_OEM_2;
        case SDL_SCANCODE_GRAVE:
            return VK_OEM_3;
        case SDL_SCANCODE_LEFTBRACKET:
            return VK_OEM_4;
        case SDL_SCANCODE_BACKSLASH:
        case SDL_SCANCODE_NONUSHASH:
            return VK_OEM_5;
        case SDL_SCANCODE_RIGHTBRACKET:
            return VK_OEM_6;
        case SDL_SCANCODE_APOSTROPHE:
            return VK_OEM_7;
        default:
            return 0;
    }
}

}  // namespace

int vk_from_sdl_key(int keycode, int scancode) {
    const int known = re::sdl::vk_from_key(keycode);
    // Before the punctuation: the 4 of a French keyboard is an apostrophe without Shift.
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_0 && !letter_or_digit(known))
        return scancode == SDL_SCANCODE_0 ? '0' : '1' + (scancode - SDL_SCANCODE_1);
    if (known) return known;
    return vk_from_place(scancode);
}

void HeldKeys::handle(const void* event) {
    const SDL_Event& e = *static_cast<const SDL_Event*>(event);
    if (e.type == SDL_WINDOWEVENT) {
        if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST || e.window.event == SDL_WINDOWEVENT_MINIMIZED)
            std::fill(std::begin(keys_), std::end(keys_), false);
        return;
    }
    if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) return;
    const int vk = vk_from_sdl_key(e.key.keysym.sym, e.key.keysym.scancode);
    // Alt+Enter and Cmd+Enter switch the window, the game does not see that Enter (re::sdl::Window).
    if (e.type == SDL_KEYDOWN && vk == VK_RETURN && (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI)) != 0) return;
    if (vk) keys_[vk & 0xff] = e.type == SDL_KEYDOWN;
}

}  // namespace silver
