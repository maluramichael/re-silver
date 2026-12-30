// Ring menu (engine/ui/pie_menu.h).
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

enum class Pressed { None, Left, Right };

UiInput input(int x, int y, Pressed pressed) {
    UiInput in = mouse_at(x, y);
    in.left_pressed = pressed == Pressed::Left, in.right_pressed = pressed == Pressed::Right;
    return in;
}

ItemView axe_in_slot_5() {
    ItemView axe;
    axe.id = 7, axe.icon = {"p_main", 20}, axe.slot = 5;
    return axe;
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
                  a.sound == (allowed ? MenuSound::Open : MenuSound::Refused),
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
                  (a.sound == MenuSound::Refused) != allowed,
              "backpack " + std::to_string(int(e)) + ": only the inventory opens");
    }
}

// Ring menu against the exe (0x4f44f0, 0x4f4d90, 0x4f3590, 0x4f5b00, addresses in docs/module-oberflaeche.md).
SILVER_TEST(ui_pie_geometry) {
    check(PieMenu::slot_at(0, -80) == 0 && PieMenu::slot_at(80, 0) == 2 && PieMenu::slot_at(0, 80) == 4 &&
              PieMenu::slot_at(-300, 0) == 6 && PieMenu::slot_at(-20, -80) == 0 && PieMenu::slot_at(0, 0) == -1,
          "slot by direction at any distance, none at the centre");
    const int want[8][2] = {{0, -60}, {42, -42}, {60, 0}, {42, 42}, {0, 60}, {-42, 42}, {-60, 0}, {-42, -42}};
    for (int i = 0; i < PieMenu::kSlots; ++i) {
        int x = 0, y = 0;
        PieMenu::slot_offset(i, PieMenu::kSlotRadius, &x, &y);
        check(x == want[i][0] && y == want[i][1] && PieMenu::slot_at(x, y) == i, "place of slot " + std::to_string(i));
    }
    check(PieMenu::charge_frame(0, 40) == 0 && PieMenu::charge_frame(20, 40) == 28 &&
              PieMenu::charge_frame(39, 40) == 55 && PieMenu::charge_frame(40, 40) == -1,
          "charge ring: 0 empty, no overlay when full");
}

SILVER_TEST_DATA(ui_pie_menu) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    PieMenu pie(assets);
    pie.open(20, 470);
    check(pie.center_x() == 100 && pie.center_y() == 380, "centre stays 100 pixels inside the picture");
    pie.open(300, 200);
    PartyView party;
    party.heroes.resize(2);
    // Order of the submenus (exe 0x4f3fc0)
    const PieCategory order[] = {PieCategory::Food,        PieCategory::MagicOrbs, PieCategory::Ranged,
                                 PieCategory::MagicItems,  PieCategory::Backpack,  PieCategory::Shields,
                                 PieCategory::HandWeapons, PieCategory::Specials};
    for (int i = 0; i < PieMenu::kSlots; ++i) {
        int x = 0, y = 0;
        PieMenu::slot_offset(i, PieMenu::kSlotRadius, &x, &y);
        pie.open(300, 200);
        pie.update(input(300 + x, 200 + y, Pressed::Left), party);
        check(pie.category() == order[i] && pie.level() != PieMenu::Level::Root, "submenu " + std::to_string(i));
    }
    // Items sit in their own slot, also with gaps
    party.items[size_t(PieCategory::HandWeapons)] = {axe_in_slot_5()};
    pie.open(300, 200);
    pie.enter(PieCategory::HandWeapons);
    PieAction a = pie.update(input(300, 140, Pressed::Left), party);
    check(a.kind == PieAction::None && a.sound == MenuSound::Refused, "empty slot: nothing happens");
    a = pie.update(input(258, 242, Pressed::Left), party);
    check(a.kind == PieAction::Use && a.item_id == 7 && pie.hovered(party) != nullptr, "item in slot 5 is used");
    party.items[size_t(PieCategory::HandWeapons)][0].available = false;
    a = pie.update(input(258, 242, Pressed::Left), party);
    check(a.kind == PieAction::None && pie.hovered(party) == nullptr, "item of another hero: refused");
    // Centre: next hero, the submenu stays; right click: one level up, far outside it closes
    a = pie.update(input(310, 210, Pressed::Left), party);
    check(a.kind == PieAction::CycleHero && pie.over_center() && pie.level() == PieMenu::Level::Category,
          "click on the centre: next hero");
    a = pie.update(input(300, 289, Pressed::Right), party);
    check(a.kind == PieAction::None && pie.level() == PieMenu::Level::Root, "right click at 89 pixels: one level up");
    pie.enter(PieCategory::HandWeapons);
    a = pie.update(input(300, 291, Pressed::Right), party);
    check(a.kind == PieAction::Close, "right click at 91 pixels closes everything");
}

SILVER_TEST_DATA(ui_pie_menu_drawing) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    PieMenu pie(assets);
    PartyView party;
    party.heroes.resize(2);
    ItemView axe = axe_in_slot_5();
    axe.available = false;
    party.items[size_t(PieCategory::HandWeapons)] = {axe};
    // Stars only at slots with a submenu, the scene keeps its brightness
    const auto star = [&](PieMenu& menu) {
        Surface s(640, 480);
        s.clear(0x123456);
        menu.update(input(300, 260, Pressed::None), party);  // slot 4 marked
        menu.draw(s, party);
        check(s.pixels()[0] == 0x123456 && s.pixels()[200 * 640 + 335] == 0x123456, "scene not darkened");
        return s.pixels()[200 * 640 + 300 + PieMenu::kStarRadius] != 0x123456;
    };
    pie.open(300, 200);
    check(star(pie), "root: star outside the slot");
    pie.enter(PieCategory::HandWeapons);
    check(!star(pie), "items: no star");
}
