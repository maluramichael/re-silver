// Keys on macOS and Linux (engine/platform/keys_sdl.h): layouts other than the US one, number pad and Pause.
#ifndef _WIN32
#include <SDL.h>

#include <string>

#include "check.h"
#include "game/key_bindings.h"
#include "game/key_names.h"
#include "platform/os.h"
#include "platform/window.h"

using namespace silver;
using silver::test::check;

namespace {

struct Key {
    const char* name;
    int keycode;
    SDL_Scancode place;
    int vk;
};

void push(Uint32 type, const Key& key, Uint16 mod = 0) {
    SDL_Event e = {};
    e.type = type;
    e.key.keysym.sym = key.keycode;
    e.key.keysym.scancode = key.place;
    e.key.keysym.mod = mod;
    e.key.state = type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
    SDL_PushEvent(&e);
}

// The window reports each key while it is held, and nothing else.
void check_keys(const std::string& layout, std::initializer_list<Key> keys) {
    Window win("test keys", 64, 48);
    for (const Key& key : keys) {
        push(SDL_KEYDOWN, key);
        win.pump_messages();
        std::string held;
        for (int vk = 1; vk < 256; ++vk)
            if (win.key_down(vk)) held += " " + std::to_string(vk);
        check(held == " " + std::to_string(key.vk),
              layout + ", " + key.name + ": expected " + std::to_string(key.vk) + ", held" + held);
        push(SDL_KEYUP, key);
        win.pump_messages();
        check(!win.key_down(key.vk), layout + ", " + key.name + ": released");
    }
}

int binding(game::KeyAction action) {
    return game::KeyBindings().vk[int(action)];
}

}  // namespace

SILVER_TEST(keys_sdl_us_layout) {
    check_keys("US", {{"W", SDLK_w, SDL_SCANCODE_W, 'W'},
                      {"1", SDLK_1, SDL_SCANCODE_1, '1'},
                      {"0", SDLK_0, SDL_SCANCODE_0, '0'},
                      {"apostrophe", SDLK_QUOTE, SDL_SCANCODE_APOSTROPHE, VK_OEM_7},
                      {"F1", SDLK_F1, SDL_SCANCODE_F1, VK_F1},
                      {"Tab", SDLK_TAB, SDL_SCANCODE_TAB, VK_TAB}});
}

SILVER_TEST(keys_sdl_german_layout) {
    check_keys("German", {{"Ä selects all heroes", 0xe4, SDL_SCANCODE_APOSTROPHE, binding(game::KeyAction::SelectAll)},
                          {"Ö", 0xf6, SDL_SCANCODE_SEMICOLON, VK_OEM_1},
                          {"Ü", 0xfc, SDL_SCANCODE_LEFTBRACKET, VK_OEM_4},
                          {"Z where the US has Y", SDLK_z, SDL_SCANCODE_Y, 'Z'}});
}

SILVER_TEST(keys_sdl_russian_layout) {
    check_keys("Russian", {{"W", 0x446, SDL_SCANCODE_W, 'W'},
                           {"A", 0x444, SDL_SCANCODE_A, 'A'},
                           {"M opens the map", 0x44c, SDL_SCANCODE_M, binding(game::KeyAction::Map)},
                           {"E beside the apostrophe", 0x44d, SDL_SCANCODE_APOSTROPHE, VK_OEM_7}});
}

SILVER_TEST(keys_sdl_french_layout) {
    check_keys("French", {{"1 selects hero 1", SDLK_AMPERSAND, SDL_SCANCODE_1, binding(game::KeyAction::Hero1)},
                          {"2", 0xe9, SDL_SCANCODE_2, '2'},
                          {"4 is not the apostrophe", SDLK_QUOTE, SDL_SCANCODE_4, '4'},
                          {"6 is not the minus", SDLK_MINUS, SDL_SCANCODE_6, '6'},
                          {"0", 0xe0, SDL_SCANCODE_0, '0'},
                          {"Z where the US has W", SDLK_z, SDL_SCANCODE_W, 'Z'},
                          {"M where the US has the semicolon", SDLK_m, SDL_SCANCODE_SEMICOLON, 'M'}});
}

// What the launcher offers: Num0 to Num9 for every action, Pause for the menu.
SILVER_TEST(keys_sdl_number_pad_and_pause) {
    check_keys("any", {{"Num0", SDLK_KP_0, SDL_SCANCODE_KP_0, game::binding_key_code("Num0")},
                       {"Num1", SDLK_KP_1, SDL_SCANCODE_KP_1, game::binding_key_code("Num1")},
                       {"Num9", SDLK_KP_9, SDL_SCANCODE_KP_9, game::binding_key_code("Num9")},
                       {"decimal point", SDLK_KP_PERIOD, SDL_SCANCODE_KP_PERIOD, VK_DECIMAL},
                       {"Pause", SDLK_PAUSE, SDL_SCANCODE_PAUSE, game::key_code("Pause")}});
}

// As before with the keys of anvil: nothing stays held, and the game does not see the Enter of Alt+Enter.
SILVER_TEST(keys_sdl_focus_and_alt_enter) {
    Window win("test keys", 64, 48);
    push(SDL_KEYDOWN, {"W", SDLK_w, SDL_SCANCODE_W, 'W'});
    win.pump_messages();
    check(win.key_down('W'), "W is held");
    SDL_Event e = {};
    e.type = SDL_WINDOWEVENT;
    e.window.windowID = SDL_GetWindowID(static_cast<SDL_Window*>(win.handle()));
    e.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    SDL_PushEvent(&e);
    win.pump_messages();
    check(!win.key_down('W'), "not after the window lost the focus");
    push(SDL_KEYDOWN, {"Enter", SDLK_RETURN, SDL_SCANCODE_RETURN, VK_RETURN}, KMOD_LALT);
    win.pump_messages();
    check(!win.key_down(VK_RETURN) && win.take_mode_changed(), "Alt+Enter switches the window");
}
#endif  // _WIN32
