#pragma once
#include "game/input.h"

namespace silver {
class Window;
}

namespace silver::game {

// Eingabe eines Takts aus dem Fenster (Maus in Pixeln der Ausgabe, Tasten, Umschalttasten) und die Flanken zum
// vorigen Takt. Eine Stelle für die Schleife in app/game_shell.cpp und den Fenstertest des internen Menüs
// (tests/test_menu_window.cpp): beide gehen so denselben Weg von der Fensternachricht bis zum InputFrame.
class WindowInput {
public:
    // Ob die Flanken (gedrückt, losgelassen) in diesem Schritt gebildet werden: nur im ersten Schritt eines Bilds, ein
    // Tastendruck gilt einmal.
    enum class Edges { No, Yes };

    // Füllt `in` (output_w und output_h müssen gesetzt sein). `swap_buttons`: Handbuch S. 5 "Reverses the mouse
    // buttons" (Settings::left_hand_mouse).
    void read(const Window& win, InputFrame& in, Edges edges, bool swap_buttons);

private:
    bool prev_left_ = false, prev_right_ = false;
    bool keys_[256] = {};
};

}  // namespace silver::game
