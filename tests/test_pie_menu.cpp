// Ring menu (engine/ui/pie_menu.h): what opening it does to the pointer and the state of a transformed hero. The rest
// of the menu is tested in test_ui.cpp (ui_pie_*).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "gfx/surface.h"
#include "ui/pie_menu.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::ui;
using silver::test::check;

namespace {

UiInput mouse_at(int x, int y) {
    UiInput in;
    in.mouse_x = x, in.mouse_y = y;
    return in;
}

}  // namespace

// Near an edge the centre moves inwards and the pointer has to follow it (exe 0x4f6020).
SILVER_TEST_DATA(ui_pie_menu_pointer) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    PieMenu pie(assets);
    check(pie.open(20, 470) && pie.center_x() == 100 && pie.center_y() == 380, "bottom left: the pointer follows");
    check(pie.open(300, 5) && pie.center_x() == 300 && pie.center_y() == 100, "top: the pointer follows");
    check(!pie.open(300, 200) && pie.center_x() == 300 && pie.center_y() == 200, "elsewhere it stays where it is");
}

// A transformed hero (exe 0x10000000, 0x4f2bd0, 0x4f4d90): food, backpack and inventory open, the rest is dithered.
SILVER_TEST_DATA(ui_pie_menu_food_only) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    PieMenu pie(assets);
    PartyView party;
    party.heroes.resize(1);
    const auto click = [&](int slot) {
        int x = 0, y = 0;
        PieMenu::slot_offset(slot, PieMenu::kSlotRadius, &x, &y);
        UiInput in = mouse_at(300 + x, 200 + y);
        in.left_pressed = true;
        return pie.update(in, party);
    };
    const auto picture = [&](bool food_only) {
        party.food_only = food_only;
        Surface s(640, 480);
        s.clear(0x123456);
        pie.draw(s, party);
        return std::vector<uint32_t>(s.pixels(), s.pixels() + size_t(640) * 480);
    };
    const auto changed = [&](int slot) {  // does the picture in the ring of this slot differ in the restricted state?
        pie.update(mouse_at(300, 260), party);
        const std::vector<uint32_t> free = picture(false), limited = picture(true);
        int x = 0, y = 0, n = 0;
        PieMenu::slot_offset(slot, PieMenu::kSlotRadius, &x, &y);
        for (int dy = -10; dy <= 10; ++dy)
            for (int dx = -10; dx <= 10; ++dx) {
                const size_t at = size_t(200 + y + dy) * 640 + size_t(300 + x + dx);
                n += free[at] != limited[at];
            }
        return n > 0;
    };
    for (int i = 0; i < PieMenu::kSlots; ++i) {
        const bool allowed = PieCategory(i) == PieCategory::Food || PieCategory(i) == PieCategory::Backpack;
        pie.open(300, 200);
        check(changed(i) != allowed, "root " + std::to_string(i) + ": dithered unless food or backpack");
        party.food_only = true;
        const PieAction a = click(i);
        check((pie.level() != PieMenu::Level::Root) == allowed &&
                  a.sound == (allowed ? PieSound::Open : PieSound::Refused),
              "root " + std::to_string(i) + ": opens only food and backpack");
    }
    for (const BackpackEntry e : {BackpackEntry::Inventory, BackpackEntry::Potions, BackpackEntry::Keys}) {
        const bool allowed = e == BackpackEntry::Inventory;
        pie.open(300, 200);
        pie.enter(PieCategory::Backpack);
        check(changed(int(e)) != allowed, "backpack " + std::to_string(int(e)) + ": dithered unless inventory");
        party.food_only = true;
        const PieAction a = click(int(e));
        check((a.kind == PieAction::OpenInventory) == allowed && pie.level() == PieMenu::Level::Backpack &&
                  (a.sound == PieSound::Refused) != allowed,
              "backpack " + std::to_string(int(e)) + ": only the inventory opens");
    }
}
