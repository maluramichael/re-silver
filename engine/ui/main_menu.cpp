#include "ui/main_menu.h"

#include <algorithm>

#include "assets/game_data.h"
#include "core/file.h"
#include "gfx/surface.h"

namespace silver::ui {
namespace {

enum ButtonId {
    kStart = 1,
    kLoad,
    kCoop,
    kOptions,
    kQuit,
    kBack,
    kLoadSlot,
    kPrefs,
    kSound,
    kKeys,
    kAutoClose,
    kEnergy,
    kAutoWeapons,
    kDialogue,
    kLeftHand,
    kControls,
    kKeysReset,
    kKeyRow0,  // bis kKeyRow0 + Zahl der Aktionen
    kYes = kKeyRow0 + 64,
    kNo
};
enum SliderId { kBright = 1, kSfx, kMusic, kSpeech };

constexpr int kScreenW = 640;

}  // namespace

MainMenu::MainMenu(const UiAssets& assets) : assets_(assets) {
    std::vector<uint8_t> raw = read_file(assets.data().path("levels/menu.raw"));
    title_ = parse_raw({raw.data(), raw.size()});
    slots_.resize(10);
    build();
}

void MainMenu::set_settings(const MenuSettings& s) {
    settings_ = s;
    build();
}

void MainMenu::set_save_slots(std::vector<SaveSlot> slots) {
    slots_ = std::move(slots);
    build();
}

void MainMenu::open(Page p) {
    page_ = p;
    capture_ = -1;
    build();
}

void MainMenu::set_key_rows(KeyRows rows) {
    key_rows_ = std::move(rows);
    build();
}

void MainMenu::build_keys() {
    const UiStrings& t = assets_.strings();
    // Zwei Spalten; die Zeilenhöhe schrumpft, bis alle Aktionen zwischen Titel und Knöpfen Platz haben.
    const int rows_per_column = std::max(1, (int(key_rows_.labels.size()) + 1) / 2);
    const int step = std::min(30, 315 / rows_per_column);
    for (size_t i = 0; i < key_rows_.labels.size() && i < settings_.keys.size(); ++i) {
        const int col = int(i) / rows_per_column, row = int(i) % rows_per_column;
        const std::string key = int(i) == capture_ ? "..." : key_rows_.name(settings_.keys[i]);
        buttons_.emplace_back(kKeyRow0 + int(i), Rect{20 + col * 310, 68 + row * step, 300, step - 2},
                              key_rows_.labels[i] + ":  " + (key.empty() ? "-" : key));
    }
    buttons_.emplace_back(kKeysReset, Rect{140, 390, 170, 30}, assets_.own(Own::Defaults));
    buttons_.emplace_back(kBack, Rect{330, 390, 170, 30}, t.get("BACK"));
}

// Wartet eine Zeile auf eine Taste: Esc bricht ab, jede belegbare Taste wird zugewiesen (eine andere Aktion mit dieser
// Taste bekommt die bisherige, Tausch).
MenuAction MainMenu::capture_key(const UiInput& in) {
    MenuAction act;
    if (in.key(kKeyEscape)) {
        capture_ = -1;
        build();
        return act;
    }
    for (int vk = 1; vk < 256; ++vk) {
        if (!in.key(vk) || !key_rows_.bindable(vk)) continue;
        std::vector<int>& k = settings_.keys;
        const int old = k[size_t(capture_)];
        for (size_t i = 0; i < k.size(); ++i)
            if (int(i) != capture_ && k[i] == vk) k[i] = old;
        k[size_t(capture_)] = vk;
        capture_ = -1;
        build();
        act.kind = MenuAction::SettingsChanged;
        break;
    }
    return act;
}

std::string MainMenu::on_off(bool v) const {
    return assets_.strings().get(v ? "ON" : "OFF");
}

std::string MainMenu::dialogue_text() const {
    static const char* keys[] = {"COM_TEXT", "COM_SPE", "COM_D&S"};
    return assets_.strings().get(keys[settings_.dialogue % 3]);
}

void MainMenu::build_prefs() {
    const UiStrings& t = assets_.strings();
    sliders_.emplace_back(kBright, 470, 120, 100, settings_.brightness);
    slider_labels_.push_back(t.get("BRIGHT"));
    const int x = 390, w = 160, h = 28;
    int y = 150;
    auto row = [&](int id, std::string label) {
        buttons_.emplace_back(id, Rect{x, y, w, h}, std::move(label));
        y += 36;
    };
    row(kAutoClose, on_off(settings_.menu_auto_close));
    row(kEnergy, t.get(settings_.energy_always ? "ALWAYS" : "BATTLES"));
    row(kAutoWeapons, on_off(settings_.auto_change_weapons));
    row(kDialogue, dialogue_text());
    row(kLeftHand, on_off(settings_.left_hand_mouse));
    row(kControls, assets_.own(settings_.modern_controls ? Own::Modern : Own::Classic));
    buttons_.emplace_back(kBack, Rect{240, 390, 160, 30}, t.get("BACK"));
}

void MainMenu::build() {
    const UiStrings& t = assets_.strings();
    buttons_.clear();
    sliders_.clear();
    slider_labels_.clear();
    auto column = [&](int y0, int step, std::initializer_list<std::pair<int, const char*>> items) {
        int y = y0;
        for (const auto& it : items) {
            buttons_.emplace_back(it.first, Rect{170, y, 300, step}, t.get(it.second));
            y += step;
        }
    };
    switch (page_) {
        case Page::Main:
            column(330, 28, {{kStart, "START"}, {kLoad, "LOAD"}, {kCoop, ""}, {kOptions, "OPTIONS"}, {kQuit, "QUIT"}});
            buttons_[2].set_label(assets_.own(Own::Coop));
            break;
        case Page::Load: {
            std::vector<std::string> names;
            names.reserve(slots_.size());
            for (size_t i = 0; i < slots_.size(); ++i)
                names.push_back(std::to_string(i + 1) + ".  " + (slots_[i].used ? slots_[i].name : t.get("EMPTY")));
            saves_ = ListBox(kLoadSlot, Rect{150, 110, 340, 10 * 22}, 22);
            saves_.set_items(names);
            buttons_.emplace_back(kLoadSlot, Rect{150, 350, 160, 30}, t.get("LOAD"));
            buttons_.emplace_back(kBack, Rect{330, 350, 160, 30}, t.get("BACK"));
            break;
        }
        case Page::Options:
            column(150, 34, {{kPrefs, "PREFS"}, {kSound, "SOUND"}, {kKeys, "CON_KEY"}, {kBack, "BACK"}});
            buttons_[2].set_enabled(key_rows_.name != nullptr);
            break;
        case Page::Prefs:
            build_prefs();
            break;
        case Page::Keys:
            build_keys();
            break;
        case Page::Sound:
            sliders_.emplace_back(kSfx, 450, 170, 100, settings_.sfx_volume);
            sliders_.emplace_back(kMusic, 450, 220, 100, settings_.music_volume);
            sliders_.emplace_back(kSpeech, 450, 270, 100, settings_.speech_volume);
            slider_labels_ = {t.get("SFX_VOL"), t.get("MUS_VOL"), t.get("SPEC_VOL")};
            buttons_.emplace_back(kBack, Rect{240, 340, 160, 30}, t.get("BACK"));
            break;
        case Page::ConfirmQuit:
            buttons_.emplace_back(kYes, Rect{190, 260, 120, 30}, t.get("YES"));
            buttons_.emplace_back(kNo, Rect{330, 260, 120, 30}, t.get("NO"));
            break;
    }
}

bool MainMenu::toggle_setting(int id) {
    switch (id) {
        case kAutoClose:
            settings_.menu_auto_close = !settings_.menu_auto_close;
            break;
        case kEnergy:
            settings_.energy_always = !settings_.energy_always;
            break;
        case kAutoWeapons:
            settings_.auto_change_weapons = !settings_.auto_change_weapons;
            break;
        case kDialogue:
            settings_.dialogue = (settings_.dialogue + 1) % 3;
            break;
        case kLeftHand:
            settings_.left_hand_mouse = !settings_.left_hand_mouse;
            break;
        case kControls:
            settings_.modern_controls = !settings_.modern_controls;
            break;
        default:
            return false;
    }
    return true;
}

void MainMenu::on_button(int fired, MenuAction& act) {
    switch (fired) {
        case kStart:
            act.kind = MenuAction::NewGame;
            break;
        case kLoad:
            open(Page::Load);
            break;
        case kCoop:
            act.kind = MenuAction::Coop;
            break;
        case kOptions:
            open(Page::Options);
            break;
        case kQuit:
            open(Page::ConfirmQuit);
            break;
        case kBack:
            open(page_ == Page::Prefs || page_ == Page::Sound || page_ == Page::Keys ? Page::Options : Page::Main);
            break;
        case kKeys:
            open(Page::Keys);
            break;
        case kKeysReset:
            settings_.keys = key_rows_.defaults;
            build();
            act.kind = MenuAction::SettingsChanged;
            break;
        case kPrefs:
            open(Page::Prefs);
            break;
        case kSound:
            open(Page::Sound);
            break;
        case kYes:
            act.kind = MenuAction::Quit;
            break;
        case kNo:
            open(Page::Main);
            break;
        case kLoadSlot: {
            int sel = saves_.selected();
            if (sel >= 0 && size_t(sel) < slots_.size() && slots_[size_t(sel)].used) {
                act.kind = MenuAction::Load;
                act.slot = sel;
            }
            break;
        }
        default:
            if (toggle_setting(fired)) break;
            if (fired >= kKeyRow0 && fired < kKeyRow0 + 64) {
                capture_ = fired - kKeyRow0;
                build();
            }
            break;
    }
    if (fired >= kAutoClose && fired <= kControls) {
        act.kind = MenuAction::SettingsChanged;
        int sel = saves_.selected();
        build();
        saves_.set_selected(sel);
    }
}

MenuAction MainMenu::update(const UiInput& in) {
    MenuAction act;
    if (page_ == Page::Keys && capture_ >= 0) return capture_key(in);
    const bool back = in.key(kKeyEscape) || in.right_pressed;
    if (back && page_ != Page::Main) {
        open(page_ == Page::Prefs || page_ == Page::Sound || page_ == Page::Keys ? Page::Options : Page::Main);
        return act;
    }
    for (Slider& s : sliders_) {
        if (!s.update(in)) continue;
        switch (s.id()) {
            case kBright:
                settings_.brightness = s.value();
                break;
            case kSfx:
                settings_.sfx_volume = s.value();
                break;
            case kMusic:
                settings_.music_volume = s.value();
                break;
            case kSpeech:
                settings_.speech_volume = s.value();
                break;
            default:
                break;
        }
        act.kind = MenuAction::SettingsChanged;
    }
    if (page_ == Page::Load) saves_.update(in);
    int fired = 0;
    for (Button& b : buttons_)
        if (b.update(in)) fired = b.id();
    if (page_ == Page::Load && in.key(kKeyReturn)) fired = kLoadSlot;
    on_button(fired, act);
    return act;
}

void MainMenu::draw_widgets(Surface& s) const {
    const Font& big = assets_.font("font");
    const Font& sys = assets_.font("systfont");
    const Palette& normal = assets_.text_palette(TextColor::Grey);
    const Palette& hot = assets_.text_palette(TextColor::Brown);
    for (size_t i = 0; i < sliders_.size(); ++i) {
        const Slider& sl = sliders_[i];
        sys.draw(s, normal, 100, sl.rect().y + (sl.rect().h - sys.line_height()) / 2, slider_labels_[i]);
        sl.draw(s, assets_.sprites("slider"), assets_.palette());
    }
    for (const Button& b : buttons_) {
        if ((page_ == Page::Prefs && b.id() != kBack) || (page_ == Page::Keys && b.id() >= kKeyRow0))
            shade_rect(s, b.rect(), 0x302010, 120);
        b.draw_text(s, page_ == Page::Prefs || page_ == Page::Load || page_ == Page::Keys ? sys : big,
                    b.enabled() ? normal : assets_.text_palette(TextColor::Purple1), hot);
    }
}

void MainMenu::draw(Surface& s) const {
    if (show_title_) {
        s.clear(0);
        s.blit(title_.image, title_.palette, (s.width() - title_.image.width) / 2,
               (s.height() - title_.image.height) / 2);
    }
    const Font& big = assets_.font("font");
    const Font& sys = assets_.font("systfont");
    const Palette& normal = assets_.text_palette(TextColor::Grey);
    const Palette& hot = assets_.text_palette(TextColor::Brown);
    const UiStrings& t = assets_.strings();
    auto title = [&](const std::string& text, int y) {
        big.draw(s, assets_.text_palette(TextColor::Brown), (kScreenW - big.text_width(text)) / 2, y, text);
    };

    if (page_ == Page::Main) {
        shade_rect(s, Rect{180, 324, 280, 152}, 0, 110);
        for (const Button& b : buttons_) b.draw_text(s, big, normal, hot);
        return;
    }
    shade_rect(s, Rect{0, 0, s.width(), s.height()}, 0, 150);
    switch (page_) {
        case Page::Load:
            title(t.get("LOAD"), 64);
            saves_.draw(s, sys, normal, hot);
            frame_rect(s, Rect{saves_.rect().x - 4, saves_.rect().y - 4, saves_.rect().w + 8, saves_.rect().h + 8},
                       assets_.palette().color(9));
            break;
        case Page::Options:
            title(t.get("OPTIONS"), 90);
            break;
        case Page::Prefs: {
            title(t.get("PREFS"), 50);
            const char* labels[] = {"MENU_SET", "ENERGY", "AUTO_RAN", "DIALOGUE", "LFTMOUSE"};
            for (int i = 0; i < 5; ++i) sys.draw(s, normal, 100, 150 + i * 36 + 6, t.get(labels[i]));
            sys.draw(s, normal, 100, 150 + 5 * 36 + 6,
                     assets_.own(Own::Controls));  // Zusatz von re-silver, kein Text der ENG
            break;
        }
        case Page::Sound:
            title(t.get("SOUND"), 90);
            break;
        case Page::Keys:
            title(t.get("CON_KEY"), 20);
            break;
        case Page::ConfirmQuit:
            title(t.get("SURE"), 200);
            break;
        case Page::Main:
            break;
    }
    draw_widgets(s);
}

}  // namespace silver::ui
