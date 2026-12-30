// Teleporter for testers (engine/game/teleport, the tab of engine/game/internal_menu; docs/testing.md).
// Filter: teleport_
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "game/game_session.h"
#include "game/internal_menu.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "game/magic.h"
#include "game/settings.h"
#include "game/teleport.h"
#include "gamedata/game_database.h"
#include "platform/os.h"
#include "ui/ui_assets.h"
#include "ui/ui_input.h"
#include "world/exits.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr int kF10 = 0x79, kKeyQ = 0x51;

InputFrame pressed(int vk) {
    InputFrame f;
    f.ui.key_pressed[vk] = true;
    f.key_down[vk] = true;
    return f;
}

std::vector<TeleportArea> two_areas() {
    return {{"gno", {"boilarea", "goingdwn", "teleroom"}}, {"rain", {"wiztower"}}};
}

// Each press is one tick with the key down, then one tick with nothing: the key is let go.
struct Run {
    InternalMenu menu;
    Settings settings;
    MenuContext ctx;

    InternalMenu::Result press(int vk) {
        const InternalMenu::Result r = menu.update(pressed(vk), settings, ctx);
        menu.update(InputFrame(), settings, ctx);
        return r;
    }
    void open_teleporter() {
        press(kF10);
        press(kKeyQ);  // the last tab
    }
};

}  // namespace

// The tab exists only after set_teleporter; Area and Room wrap at their own counts; Jump closes and names the target.
SILVER_TEST(teleport_menu_rows) {
    Run plain;
    plain.open_teleporter();
    check(plain.menu.tab() == 4 && plain.menu.teleport_target().empty(), "without teleporter the last tab is Saves");

    Run r;
    r.menu.set_teleporter(two_areas());
    r.open_teleporter();
    check(r.menu.tab() == 5 && r.menu.teleport_target() == "gno/boilarea",
          "the tab Teleporter starts at the first room");
    r.press(ui::kKeyDown);
    r.press(ui::kKeyLeft);
    check(r.menu.teleport_target() == "gno/teleroom", "Room wraps back to the last room of the area");
    r.press(ui::kKeyRight);
    check(r.menu.teleport_target() == "gno/boilarea", "and forward to the first");
    r.press(ui::kKeyRight);
    r.press(ui::kKeyUp);
    r.press(ui::kKeyRight);
    check(r.menu.teleport_target() == "rain/wiztower", "another area starts at its first room");
    r.press(ui::kKeyDown);
    r.press(ui::kKeyRight);
    check(r.menu.teleport_target() == "rain/wiztower", "an area with one room stays on it");
    r.press(ui::kKeyDown);
    r.press(ui::kKeyRight);
    r.press(ui::kKeyRight);
    r.press(ui::kKeyDown);
    const InternalMenu::Result jump = r.press(ui::kKeyReturn);
    check(!r.menu.is_open() && jump.action == InternalMenu::Action::Teleport && jump.consumed, "Enter on Jump jumps");
    check(jump.room == "rain/wiztower" && jump.gear == Gear::Everything, "with target and equipment");
}

// The key that closed the menu reaches the game neither at once nor while it is held down.
SILVER_TEST(teleport_closing_key_held) {
    Run r;
    r.press(kF10);
    InternalMenu::Result res = r.menu.update(pressed(ui::kKeyEscape), r.settings, r.ctx);
    check(!r.menu.is_open() && res.consumed, "Esc closes");
    InputFrame held;
    held.key_down[ui::kKeyEscape] = true;
    res = r.menu.update(held, r.settings, r.ctx);
    check(res.consumed, "held Esc still belongs to the menu");
    res = r.menu.update(InputFrame(), r.settings, r.ctx);
    check(!res.consumed, "let go: the game has the input again");
}

// Cheats are a setting of the launcher, off by default and never in the original mode.
SILVER_TEST(teleport_setting) {
    Settings s;
    check(!s.cheats && !s.menu_cheats(), "off by default");
    s.cheats = true;
    check(s.menu_cheats() && parse_settings(format_settings(s)).cheats, "cheats=yes survives silver.ini");
    s.original_mode = true;
    check(!s.menu_cheats(), "never in the original mode");
}

// Every room of the list loads and runs, and the list has every room folder with an archive.
SILVER_TEST_DATA(teleport_every_room) {
    const GameData data(game_dir);
    const LevelTable levels = load_level_table(data);
    const std::vector<TeleportArea> areas = teleport_areas(data, levels);
    check(!areas.empty(), "areas");
    GameSession s(data);
    std::set<std::string> listed;
    int rooms = 0;
    for (const TeleportArea& a : areas)
        for (const std::string& room : a.rooms) {
            const std::string name = a.name + "/" + room;
            ++rooms;
            listed.insert(name);
            try {
                s.start_in(name);
                for (int i = 0; i < 60; ++i) s.tick();
                check(s.has_room(), name + " is loaded");
            } catch (const std::exception& e) {
                check(false, name + ": " + e.what());
            }
        }
    std::printf("    %d rooms in %d areas loaded\n", rooms, static_cast<int>(areas.size()));
    // No room folder with an archive is missing from the list.
    for (const DirEntry& zone : list_directory(data.path("levels"))) {
        if (!zone.is_directory) continue;
        for (const DirEntry& room : list_directory(data.path("levels/" + zone.name))) {
            const std::string name = zone.name + "/" + room.name;
            if (room.is_directory && !data.room_paks(name).empty())
                check(listed.count(name) == 1, name + " is in the list");
        }
    }
}

// "Everything": the backpack has each item, gold and ammunition are full and all orbs work.
SILVER_TEST_DATA(teleport_everything) {
    const GameData data(game_dir);
    const GameDatabase db = load_game_database(data);
    ItemSystem items(db, load_items_data(data));
    GameSession::Sinks sinks;
    sinks.items = &items;
    GameSession s(data, sinks);
    s.start_in("gno/boilarea");
    give_everything(s, items);
    check(items.party_has(s, 16) && items.party_has(s, 48) && items.party_has(s, ItemSystem::kLycanAmulet),
          "sword, shield, amulet");
    check(items.state().gold > 1000 && items.state().ammo["Arrows"] > 0, "gold and arrows");
    for (int orb = 0; orb < kOrbCount; ++orb) check(s.magic().orb_max_level(orb) == 2, "orb at the top level");
    for (int i = 0; i < 60; ++i) s.tick();
    check(s.has_room(), "the game runs on with all of it");
}

// Mouse: the tab wraps into a second line and is still hit; on Area and Room the left half goes back.
SILVER_TEST_DATA(teleport_mouse) {
    const GameData data(game_dir);
    const ui::UiAssets assets(data);
    Run r;
    r.menu.set_assets(assets);
    r.menu.set_teleporter(two_areas());
    r.press(kF10);
    const auto click = [&](const re::menu::Rect& rect, double across) {
        InputFrame f;
        f.output_w = 640, f.output_h = 480;
        f.ui.mouse_x = rect.x + static_cast<int>(rect.w * across), f.ui.mouse_y = rect.y + rect.h / 2;
        f.ui.left_pressed = true;
        return r.menu.update(f, r.settings, r.ctx);
    };
    re::menu::Layout g = r.menu.geometry(640, 480);
    check(g.tabs.size() == 6, "six tabs");
    if (g.tabs.size() != 6) return;
    click(g.tabs[5], 0.5);
    g = r.menu.geometry(640, 480);
    check(r.menu.tab() == 5 && g.rows.size() == 4, "the tab Teleporter with four rows");
    if (g.rows.size() != 4) return;
    click(g.rows[1], 0.25);
    check(r.menu.teleport_target() == "gno/teleroom", "left half of Room: one back");
    click(g.rows[1], 0.75);
    check(r.menu.teleport_target() == "gno/boilarea", "right half: one on");
    const InternalMenu::Result jump = click(g.rows[3], 0.5);
    check(jump.action == InternalMenu::Action::Teleport && jump.room == "gno/boilarea", "a click on Jump jumps");
}
