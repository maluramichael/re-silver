#include "game_pointer.h"

#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/input.h"
#include "game/magic_input.h"
#include "game/scene_pointer.h"
#include "game_items_ui.h"
#include "ui/ui_assets.h"

namespace silver {

using namespace silver::game;

namespace {

int kind_under_mouse(const Hover& hover) {
    switch (hover.kind) {
        case Hover::Kind::Talk:
            return ui::MouseCursor::Talk;
        case Hover::Kind::Enemy:
            return ui::MouseCursor::Attack;
        case Hover::Kind::Exit:
            return ui::MouseCursor::Exit;
        case Hover::Kind::ExitBlocked:
            return ui::MouseCursor::ExitBlocked;
        default:
            return ui::MouseCursor::Arrow;
    }
}

// Items come first, then magic, then what lies under the mouse.
int free_kind(const PointerSources& from) {
    if (from.items.cursor_kind() >= 0) return from.items.cursor_kind();
    if (from.magic.cursor() >= 0) return from.magic.cursor();
    return from.session.dialog().blocks_input() ? int(ui::MouseCursor::Arrow) : kind_under_mouse(from.input.hover());
}

}  // namespace

GamePointer::GamePointer(const ui::UiAssets& assets) : palette_(assets.palette()), cursor_(assets.sprites("mouse")) {}

void GamePointer::draw_kind(Surface& s, int kind, const ui::UiInput& in) {
    cursor_.set_kind(kind);
    cursor_.update(in.time);
    cursor_.draw(s, palette_, in.mouse_x, in.mouse_y);
}

void GamePointer::draw(Surface& s, const PointerSources& from, const ui::UiInput& in) {
    // An open window of the player (ring menu, inventory, trade) keeps its own pointer.
    const ScenePointer scene = from.items.window_open() ? ScenePointer::Free : scene_pointer(from.session);
    if (scene == ScenePointer::Hidden) return;
    if (scene != ScenePointer::Free)
        return draw_kind(s, scene == ScenePointer::Watch ? ui::MouseCursor::Book : ui::MouseCursor::Arrow, in);
    from.items.draw_cursor(s, in.mouse_x, in.mouse_y);
    draw_kind(s, free_kind(from), in);
}

}  // namespace silver
