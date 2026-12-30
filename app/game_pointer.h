#pragma once
#include "ui/cursor.h"
#include "ui/ui_input.h"

namespace silver {
class GameItemsUi;
class Surface;
struct Palette;
namespace game {
class GameSession;
class InputScheme;
class MagicInput;
}  // namespace game
namespace ui {
class UiAssets;
}

// Everything that has a say in the mouse pointer of the running game.
struct PointerSources {
    const game::GameSession& session;
    const game::InputScheme& input;
    const game::MagicInput& magic;
    const GameItemsUi& items;
};

// The mouse pointer of the running game, drawn at the mouse (in: coordinates of s).
class GamePointer {
public:
    explicit GamePointer(const ui::UiAssets& assets);

    // Chooses the picture from the state of the game.
    void draw(Surface& s, const PointerSources& from, const ui::UiInput& in);
    void draw_arrow(Surface& s, const ui::UiInput& in) { draw_kind(s, ui::MouseCursor::Arrow, in); }

private:
    void draw_kind(Surface& s, int kind, const ui::UiInput& in);

    const Palette& palette_;
    ui::MouseCursor cursor_;
};

}  // namespace silver
