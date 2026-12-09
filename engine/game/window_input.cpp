#include "game/window_input.h"

#include <utility>

#include "platform/os.h"
#include "platform/window.h"

namespace silver::game {

void WindowInput::read(const Window& win, InputFrame& in, Edges edges, bool swap_buttons) {
    const bool edge = edges == Edges::Yes;
    in.ui.mouse_x = in.output_w / 2, in.ui.mouse_y = in.output_h / 2;
    if (win.mouse_seen()) win.mouse_in(in.output_w, in.output_h, in.ui.mouse_x, in.ui.mouse_y);
    bool l = win.mouse_left(), r = win.mouse_right();
    if (swap_buttons) std::swap(l, r);
    in.ui.left_down = l, in.ui.right_down = r;
    if (edge) {
        in.ui.left_pressed = l && !prev_left_, in.ui.left_released = !l && prev_left_;
        in.ui.right_pressed = r && !prev_right_, in.ui.right_released = !r && prev_right_;
        prev_left_ = l, prev_right_ = r;
    }
    for (int k = 1; k < 256; ++k) {
        const bool d = win.key_down(k);
        in.key_down[k] = d;  // gehaltene Tasten (modernes Schema: W/A/S/D, Schild)
        if (!edge) continue;
        in.ui.key_pressed[k] = d && !keys_[k];
        keys_[k] = d;
    }
    in.alt = win.key_down(VK_MENU), in.ctrl = win.key_down(VK_CONTROL), in.shift = win.key_down(VK_SHIFT);
}

}  // namespace silver::game
