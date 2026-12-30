#include "game/internal_menu.h"

#include <algorithm>
#include <initializer_list>

#include "game/settings_menu.h"
#include "gfx/surface.h"
#include "re/background.h"
#include "ui/menu_canvas.h"
#include "ui/sprite_set.h"
#include "ui/ui_input.h"

namespace silver::game {

namespace {

using re::menu::Nav;

constexpr int kMenuScale = 3;  // Fensterbreite 160 * 3 = 480 von 640 Pixeln
constexpr int kBackdropAlpha = 110;
constexpr int kKeyQ = 0x51, kKeyE = 0x45;

// Names of the choice rows of the teleporter. All entries of a row carry the same name, label() reads the value.
constexpr const char* kAreaName = "tp_area_name";
constexpr const char* kRoomName = "tp_room_name";
constexpr const char* kGearNames[] = {"tp_carried", "tp_new_game", "tp_everything"};
constexpr const char* kTab = "Teleporter";

std::string rect_text(const re::menu::Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + "," + std::to_string(r.w) + "," + std::to_string(r.h);
}

}  // namespace

std::string geometry_text(const re::menu::Layout& layout) {
    std::string text = "Fenster " + rect_text(layout.window) + " Reiter";
    for (const re::menu::Rect& r : layout.tabs) text += " " + rect_text(r);
    text += " Zeilen";
    for (const re::menu::Rect& r : layout.rows) text += " " + rect_text(r);
    return text;
}

bool internal_menu_allowed(const MenuRun& run) {
    const bool hidden = run.background && !run.test_switch;
    return !(hidden || run.autopilot || run.combat_bot || run.scripted || run.headless);
}

bool performance_display_allowed(const MenuRun& run, bool takes_pictures) {
    return internal_menu_allowed(run) && !takes_pictures;
}

bool internal_menu_test_switch() {
    return re::background_mode("SILVER_MENU_TEST");
}

InternalMenu::InternalMenu() : menu_(settings_menu_entries(), make_hooks()) {}

re::menu::Hooks InternalMenu::make_hooks() {
    re::menu::Hooks hooks = settings_menu_hooks();
    hooks.label = [this](std::string_view id) { return label(id); };
    hooks.act = [this](const char* id) {
        const std::string_view row(id);
        pending_ = row == "load_game" ? Action::LoadGame : row == "save_game" ? Action::SaveGame : Action::Teleport;
    };
    return hooks;
}

void InternalMenu::set_teleporter(std::vector<TeleportArea> areas) {
    using re::menu::Entry;
    using re::menu::Kind;
    areas_ = std::move(areas);
    std::vector<Entry> entries = settings_menu_entries();
    if (!areas_.empty()) {
        size_t rooms = 0;
        for (const TeleportArea& a : areas_) rooms = std::max(rooms, a.rooms.size());
        area_names_.assign(areas_.size(), kAreaName);
        room_names_.assign(rooms, kRoomName);
        const auto choice = [](const char* id, const char* const* names, size_t count) {
            return Entry{id, kTab, Kind::Choice, nullptr, nullptr, 0, 0, static_cast<int>(count) - 1, 1, names};
        };
        entries.push_back(choice("tp_area", area_names_.data(), area_names_.size()));
        entries.push_back(choice("tp_room", room_names_.data(), room_names_.size()));
        entries.push_back(choice("tp_gear", kGearNames, std::size(kGearNames)));
        entries.push_back(Entry{"tp_jump", kTab, Kind::Action});
    }
    menu_ = re::menu::Menu(std::move(entries), make_hooks());
    menu_.set_allowed(allowed_);
    grey_saves();  // the new Menu has every row enabled
}

void InternalMenu::grey_saves() {
    menu_.set_enabled("load_game", ctx_.load_ok);
    menu_.set_enabled("save_game", ctx_.save_ok);
}

int InternalMenu::area() const {
    return std::min(menu_.value("tp_area"), static_cast<int>(areas_.size()) - 1);
}

std::string InternalMenu::teleport_target() const {
    if (areas_.empty()) return {};
    const TeleportArea& a = areas_[static_cast<size_t>(area())];
    const int room = std::min(menu_.value("tp_room"), static_cast<int>(a.rooms.size()) - 1);
    return a.name + "/" + a.rooms[static_cast<size_t>(room)];
}

// The row Room has as many values as the largest area. In a smaller one it wraps at the area's own count, and another
// area starts at its first room.
void InternalMenu::wrap_room(int area_before, int room_before) {
    if (areas_.empty()) return;
    const int count = static_cast<int>(areas_[static_cast<size_t>(area())].rooms.size());
    if (area() != area_before)
        menu_.set("tp_room", 0);
    else if (menu_.value("tp_room") >= count)
        menu_.set("tp_room", room_before == 0 ? count - 1 : 0);
}

std::string InternalMenu::label(std::string_view id) const {
    if (id == kAreaName) return areas_[static_cast<size_t>(area())].name;
    if (id == kRoomName) {
        const std::string target = teleport_target();
        return target.substr(target.find('/') + 1);
    }
    return menu_label(id);
}

void InternalMenu::set_assets(const ui::UiAssets& assets) {
    metrics_ = ui::make_measure_canvas(assets, kMenuScale);
}

re::menu::Layout InternalMenu::geometry(int w, int h) const {
    if (!metrics_.text_width) return {};
    return menu_.layout(metrics_, re::menu::Menu::style(metrics_, w, h, kMenuScale));
}

void InternalMenu::open(const Settings& settings) {
    pointer_known_ = false;  // die Maus liegt beim Öffnen schon irgendwo: das wählt noch nichts
    settings_to_menu(settings, menu_);
    menu_.set_developer(settings.menu_developer());
    menu_.open();
}

void InternalMenu::bind_key(const InputFrame& in) {
    for (int vk = 1; vk < 256; ++vk) {
        if (!in.ui.key(vk)) continue;
        if (vk == ui::kKeyEscape) {
            menu_.nav(Nav::Back);  // bricht das Binden ab
            return;
        }
        if (!key_name(vk).empty()) {  // andere Tasten sind keine Menütaste: weiter warten
            menu_.capture(vk);
            return;
        }
    }
}

void InternalMenu::navigate(const InputFrame& in) {
    struct KeyNav {
        int key;
        Nav nav;
    };
    static constexpr KeyNav kNavs[] = {
        {ui::kKeyUp, Nav::Up},       {ui::kKeyDown, Nav::Down},       {ui::kKeyLeft, Nav::Left},
        {ui::kKeyRight, Nav::Right}, {ui::kKeyReturn, Nav::Activate}, {ui::kKeySpace, Nav::Activate},
        {kKeyQ, Nav::PrevTab},       {kKeyE, Nav::NextTab},           {ui::kKeyEscape, Nav::Back},
    };
    for (const KeyNav& k : kNavs)
        if (in.ui.key(k.key)) menu_.nav(k.nav);
    if (in.ui.key(ui::kKeyTab)) menu_.nav(in.shift ? Nav::PrevTab : Nav::NextTab);
}

// Klick auf eine Zeile: wählen und wie Enter auslösen; Zahlenzeilen gehen links der Mitte zurück, rechts vor.
void InternalMenu::click_row(int row, bool right_half) {
    if (!menu_.select(menu_.tab(), row)) return;  // greyed out
    const re::menu::Kind kind = menu_.rows()[static_cast<size_t>(row)]->kind;
    // Area and Room have many values: like numbers, the left half goes back.
    const std::string_view id = menu_.rows()[static_cast<size_t>(row)]->id;
    if (kind == re::menu::Kind::Number || id == "tp_area" || id == "tp_room")
        menu_.nav(right_half ? Nav::Right : Nav::Left);
    else
        menu_.nav(Nav::Activate);
}

void InternalMenu::mouse(const InputFrame& in) {
    if (!metrics_.text_width) return;
    const bool click = in.ui.left_pressed || in.ui.right_pressed;
    const int x = in.ui.mouse_x, y = in.ui.mouse_y;
    const bool moved = pointer_known_ && (x != pointer_x_ || y != pointer_y_);
    pointer_known_ = true, pointer_x_ = x, pointer_y_ = y;
    if (menu_.capturing()) {
        if (click) menu_.nav(Nav::Back);  // bricht das Binden ab
        return;
    }
    const re::menu::Layout layout = geometry(in.output_w, in.output_h);
    const re::menu::Hit hit = re::menu::hit(layout, x, y);
    if (moved && hit.area == re::menu::Hit::Area::Row) menu_.select(menu_.tab(), hit.index);
    if (in.ui.right_pressed) {
        menu_.nav(Nav::Back);
        return;
    }
    if (!in.ui.left_pressed) return;
    switch (hit.area) {
        case re::menu::Hit::Area::Outside:
            menu_.close();
            break;
        case re::menu::Hit::Area::Window:
            break;
        case re::menu::Hit::Area::Tab:
            // select on the open tab would jump to its first row
            if (hit.index != menu_.tab()) menu_.select(hit.index, 0);
            break;
        case re::menu::Hit::Area::Row:
            click_row(hit.index, x >= layout.window.x + layout.window.w / 2);
            break;
    }
}

// Nach einem Klick, der das Menü geschlossen hat, hält die Taste noch: bis zum Loslassen gehört die Maus nicht dem
// Spiel.
bool InternalMenu::mouse_still_held(const InputFrame& in) {
    if (!mouse_block_) return false;
    const bool busy = in.ui.left_down || in.ui.right_down || in.ui.left_released || in.ui.right_released;
    if (!busy) mouse_block_ = false;
    return busy;
}

InternalMenu::Action InternalMenu::take_action() {
    const Action a = pending_;
    pending_ = Action::None;
    if (a == Action::None) return a;
    if (a == Action::Teleport) {
        menu_.close();
        return a;
    }
    const bool ok = a == Action::LoadGame ? ctx_.load_ok : ctx_.save_ok;
    if (!ok) return Action::None;
    menu_.close();
    return a;
}

InternalMenu::Result InternalMenu::update(const InputFrame& in, Settings& settings, const MenuContext& ctx) {
    Result r;
    ctx_ = ctx;
    grey_saves();
    const bool was_open = menu_.is_open();
    const Settings before = settings;
    const bool bot = combat_bot(), pilot = autopilot();
    const bool held = !was_open && (mouse_still_held(in) || closing_key_held(in));
    const int area_before = areas_.empty() ? 0 : area(), room_before = menu_.value("tp_room");
    if (menu_.capturing()) {
        bind_key(in);
    } else if (in.ui.key(settings.menu_key)) {
        if (was_open)
            menu_.close();
        else
            open(settings);
    } else if (was_open) {
        navigate(in);
    }
    if (was_open && menu_.is_open()) mouse(in);
    if (was_open) settings_from_menu(menu_, settings);
    if (was_open) wrap_room(area_before, room_before);
    r.action = take_action();
    if (r.action == Action::Teleport) {
        r.room = teleport_target();
        r.gear = static_cast<Gear>(menu_.value("tp_gear"));
    }
    if (was_open && !menu_.is_open()) remember_closing(in, settings.menu_key);
    r.consumed = was_open || menu_.is_open() || held;
    r.settings_changed = settings != before;
    r.dev_changed = bot != combat_bot() || pilot != autopilot();
    return r;
}

void InternalMenu::remember_closing(const InputFrame& in, int menu_key) {
    if (in.ui.left_pressed || in.ui.right_pressed) mouse_block_ = true;
    const int keys[] = {menu_key, ui::kKeyEscape, ui::kKeyReturn, ui::kKeySpace};
    for (const int vk : keys)
        if (in.ui.key(vk)) held_key_ = vk;
}

// A key that closed the menu is still down: nothing of it may reach the game.
bool InternalMenu::closing_key_held(const InputFrame& in) {
    if (held_key_ && !in.key_down[held_key_ & 0xff]) held_key_ = 0;
    return held_key_ != 0;
}

InputFrame InternalMenu::withheld(const InputFrame& in) {
    InputFrame idle;
    idle.output_w = in.output_w, idle.output_h = in.output_h;
    idle.ui.mouse_x = in.ui.mouse_x, idle.ui.mouse_y = in.ui.mouse_y;
    idle.ui.time = in.ui.time;
    return idle;
}

void InternalMenu::draw(Surface& s, const ui::UiAssets& assets) const {
    if (!menu_.is_open()) return;
    ui::shade_rect(s, ui::Rect{0, 0, s.width(), s.height()}, 0, kBackdropAlpha);
    menu_.draw(ui::make_menu_canvas(s, assets, kMenuScale), s.width(), s.height(), kMenuScale);
}

}  // namespace silver::game
