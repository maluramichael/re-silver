#pragma once
// The held keys on macOS and Linux, with the virtual-key codes of Windows.
namespace silver {

// Code of a key, 0 if Windows has no use for it here. keycode (SDL_Keycode) is what the layout prints on the key,
// scancode (SDL_Scancode) where it lies. Windows names letters after the layout, and so does this. But on a layout that
// has other signs in their place it still gives letters, digits and punctuation keys their codes: a Cyrillic F is 'F'
// there, the digit row of a French keyboard is '1' to '0', the German Ä is VK_OEM_7.
// Not the same as on Windows: which of the VK_OEM_* codes a key with an accent has differs there per layout, here it is
// the one of the US key in the same place.
int vk_from_sdl_key(int keycode, int scancode);

// Follows the key events of a window. anvil has a table of its own (re::sdl::vk_from_key) that looks at the keycode
// only, so such keys are missing there.
class HeldKeys {
public:
    // event: the SDL_Event* that the window is about to handle.
    void handle(const void* event);
    bool down(int virtual_key) const { return keys_[virtual_key & 0xff]; }

private:
    bool keys_[256] = {};
};

}  // namespace silver
