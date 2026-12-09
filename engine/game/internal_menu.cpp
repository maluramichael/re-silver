#include "game/internal_menu.h"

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

}  // namespace

bool internal_menu_allowed(const MenuRun& run) {
    const bool hidden = run.background && !run.test_switch;
    return !(hidden || run.autopilot || run.combat_bot || run.scripted || run.headless);
}

bool internal_menu_test_switch() {
    return re::background_mode("SILVER_MENU_TEST");
}

InternalMenu::InternalMenu() : menu_(settings_menu_entries(), make_hooks()) {}

re::menu::Hooks InternalMenu::make_hooks() {
    re::menu::Hooks hooks = settings_menu_hooks();
    hooks.label = [this](std::string_view id) { return label(id); };
    hooks.act = [this](const char* id) {
        pending_ = std::string_view(id) == "load_game" ? Action::LoadGame : Action::SaveGame;
    };
    return hooks;
}

std::string InternalMenu::label(std::string_view id) const {
    std::string text = menu_label(id);
    if ((id == "load_game" && !ctx_.load_ok) || (id == "save_game" && !ctx_.save_ok)) text += " (not here)";
    return text;
}

void InternalMenu::set_assets(const ui::UiAssets& assets) {
    metrics_ = ui::make_measure_canvas(assets, kMenuScale);
}

MenuGeometry InternalMenu::geometry(int w, int h) const {
    if (!metrics_.text_width) return MenuGeometry();
    return measure_menu(menu_, metrics_, MenuArea{w, h, kMenuScale});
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

void InternalMenu::select_row(int row) {
    const int count = static_cast<int>(menu_.rows().size());
    for (int i = 0; i < count && menu_.row() != row; ++i) menu_.nav(Nav::Down);
}

void InternalMenu::select_tab(int tab) {
    const int count = static_cast<int>(menu_.tabs().size());
    for (int i = 0; i < count && menu_.tab() != tab; ++i) menu_.nav(Nav::NextTab);
}

// Klick auf eine Zeile: wählen und wie Enter auslösen; Zahlenzeilen gehen links der Mitte zurück, rechts vor.
void InternalMenu::click_row(const MenuHit& hit) {
    select_row(hit.index);
    const re::menu::Kind kind = menu_.rows()[static_cast<size_t>(hit.index)]->kind;
    if (kind == re::menu::Kind::Number)
        menu_.nav(hit.right_half ? Nav::Right : Nav::Left);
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
    const MenuHit hit = hit_test(geometry(in.output_w, in.output_h), x, y);
    if (moved && hit.area == MenuHit::Area::Row) select_row(hit.index);
    if (in.ui.right_pressed) {
        menu_.nav(Nav::Back);
        return;
    }
    if (!in.ui.left_pressed) return;
    switch (hit.area) {
        case MenuHit::Area::Outside:
            menu_.close();
            break;
        case MenuHit::Area::Panel:
            break;
        case MenuHit::Area::Tab:
            select_tab(hit.index);
            break;
        case MenuHit::Area::Row:
            click_row(hit);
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
    const bool ok = a == Action::LoadGame ? ctx_.load_ok : ctx_.save_ok;
    if (!ok) return Action::None;  // die Zeile zeigt "(not here)"
    menu_.close();
    return a;
}

InternalMenu::Result InternalMenu::update(const InputFrame& in, Settings& settings, const MenuContext& ctx) {
    Result r;
    ctx_ = ctx;
    const bool was_open = menu_.is_open();
    const Settings before = settings;
    const bool bot = combat_bot(), pilot = autopilot();
    const bool held = !was_open && mouse_still_held(in);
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
    r.action = take_action();
    if (was_open && !menu_.is_open() && (in.ui.left_pressed || in.ui.right_pressed)) mouse_block_ = true;
    r.consumed = was_open || menu_.is_open() || held;
    r.settings_changed = settings != before;
    r.dev_changed = bot != combat_bot() || pilot != autopilot();
    return r;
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
