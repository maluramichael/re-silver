// Co-op page (docs/coop.md): name, figure, host and join from the main menu, open and close from the game.
#include <string>

#include "assets/game_data.h"
#include "check.h"
#include "ui/coop_page.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::ui;
using silver::test::check;

namespace {

CoopAction click(CoopPage& page, const Rect& r) {
    UiInput in;
    in.mouse_x = r.x + r.w / 2;
    in.mouse_y = r.y + r.h / 2;
    in.left_down = in.left_pressed = true;
    const CoopAction pressed = page.update(in, "");
    in.left_down = in.left_pressed = false;
    in.left_released = true;
    const CoopAction released = page.update(in, "");
    return released.kind == CoopAction::None ? pressed : released;
}

CoopAction press(CoopPage& page, const std::string& label) {
    for (const Button& b : page.buttons())
        if (b.label() == label) return click(page, b.rect());
    return {};
}

}  // namespace

SILVER_TEST_DATA(ui_coop_page) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    CoopPage page(assets, {{"Cagen", 1}, {"Chiaro", 2}});
    const std::string join = assets.own(Own::CoopJoin);
    page.set_player("Silver", 0);
    page.open(CoopPage::Mode::MainMenu);
    check(press(page, assets.own(Own::CoopNewGame)).kind == CoopAction::HostNewGame, "main menu: host a new game");
    check(press(page, assets.own(Own::CoopSavedGame)).kind == CoopAction::HostSavedGame, "or a saved one");
    check(press(page, join).kind == CoopAction::None, "nothing to join yet");
    page.set_games({"Host 1/3", "Other 2/3"});
    const CoopAction listed = press(page, join);
    check(listed.kind == CoopAction::JoinListed && listed.index == 0, "the first game found is chosen");
    check(click(page, CoopPage::figure_rect(1)).kind == CoopAction::Changed && page.figure() == 1, "a click: figure");
    click(page, CoopPage::name_rect());
    check(page.update(UiInput(), " 2").kind == CoopAction::Changed && page.name() == "Silver 2", "the name is typed");
    page.update(UiInput(), std::string(100, 'x'));
    check(page.name().size() == 16, "and has an end");
    click(page, CoopPage::address_rect());
    page.update(UiInput(), "192.0.2.7");
    check(page.address() == "192.0.2.7" && press(page, join).kind == CoopAction::JoinAddress, "an address goes first");
}

SILVER_TEST_DATA(ui_coop_page_in_the_game) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    CoopPage page(assets, {{"Cagen", 1}});
    page.open(CoopPage::Mode::ClosedGame);
    check(press(page, assets.own(Own::CoopOpen)).kind == CoopAction::OpenGame, "open the running game");
    page.open(CoopPage::Mode::OpenGame);
    check(press(page, assets.own(Own::CoopClose)).kind == CoopAction::CloseGame, "and close it again");
    UiInput esc;
    esc.key_pressed[kKeyEscape] = true;
    check(page.update(esc, "").kind == CoopAction::Back, "Esc goes back");
}
