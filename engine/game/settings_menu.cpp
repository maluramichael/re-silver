#include "game/settings_menu.h"

#include <iterator>

#include "game/key_names.h"
#include "game/settings.h"

namespace silver::game {

namespace {

using re::menu::Entry;
using re::menu::Kind;
using re::menu::Menu;

constexpr const char* kDialogueNames[] = {"text", "speech", "both"};
constexpr const char* kControlNames[] = {"classic", "modern"};

constexpr int kVolumeStep = 10;
constexpr int kBrightnessStep = 5;

// Reihenfolge: je Reiter von oben nach unten.
constexpr Entry kEntries[] = {
    {"energy_always", "Game", Kind::Toggle, "options", "energy_bar_always", 1},
    {"auto_weapon", "Game", Kind::Toggle, "options", "auto_weapon_change", 1},
    {"menu_auto_close", "Game", Kind::Toggle, "options", "menu_auto_close", 1},
    {"dialogue", "Game", Kind::Choice, "options", "dialogue", 1, 0, 2, 1, kDialogueNames},
    {"left_hand_mouse", "Game", Kind::Toggle, "options", "left_handed_mouse", 0},
    {"control_scheme", "Game", Kind::Choice, "controls", "controls", 0, 0, 1, 1, kControlNames},
    {"save_anywhere", "Game", Kind::Toggle, "flow", "save_anywhere", 1},
    {"unlimited_party", "Game", Kind::Toggle, "flow", "unlimited_party", 0},
    {"brightness", "Graphics", Kind::Number, "options", "brightness", 50, 0, 100, kBrightnessStep},
    {"fullscreen", "Graphics", Kind::Toggle, "display", "window", 0},
    {"integer_scaling", "Graphics", Kind::Toggle, "display", "integer_scale", 1},
    {"blur_borders", "Graphics", Kind::Toggle, "display", "borders", 1},
    {"sfx_volume", "Sound", Kind::Number, "sound", "sfx_volume", 100, 0, 100, kVolumeStep},
    {"music_volume", "Sound", Kind::Number, "sound", "music_volume", 100, 0, 100, kVolumeStep},
    {"speech_volume", "Sound", Kind::Number, "sound", "speech_volume", 100, 0, 100, kVolumeStep},
    {"menu_key", "Controls", Kind::Key, "controls", "menu_key", kDefaultMenuKey},
    {"load_game", "Saves", Kind::Action},
    {"save_game", "Saves", Kind::Action},
    // Entwicklerzeilen: nur Funktionen, die die Engine schon hat (GameView::set_combat_bot, set_autopilot).
    {"combat_bot", "Dev", Kind::Toggle, nullptr, nullptr, 0, 0, 1, 1, nullptr, true},
    {"autopilot", "Dev", Kind::Toggle, nullptr, nullptr, 0, 0, 1, 1, nullptr, true},
};

struct Label {
    const char* id;
    const char* text;
};

constexpr Label kLabels[] = {
    {"on", "On"},
    {"off", "Off"},
    {"energy_always", "Energy bars always"},
    {"auto_weapon", "Auto weapon change"},
    {"menu_auto_close", "Pie menu closes"},
    {"dialogue", "Dialogue"},
    {"text", "Text"},
    {"speech", "Speech"},
    {"both", "Text and speech"},
    {"left_hand_mouse", "Left hand mouse"},
    {"control_scheme", "Control scheme"},
    {"classic", "Classic"},
    {"modern", "Modern"},
    {"save_anywhere", "Save anywhere"},
    {"unlimited_party", "Unlimited party"},
    {"brightness", "Brightness"},
    {"fullscreen", "Fullscreen"},
    {"integer_scaling", "Whole-number scaling"},
    {"blur_borders", "Blurred borders"},
    {"sfx_volume", "Effects"},
    {"music_volume", "Music"},
    {"speech_volume", "Speech"},
    {"menu_key", "Menu key"},
    {"performance_display", "Performance display"},
    {"performance_corner", "Display corner"},
    {"small", "Small"},
    {"detailed", "Detailed"},
    {"top_left", "Top left"},
    {"top_right", "Top right"},
    {"bottom_left", "Bottom left"},
    {"bottom_right", "Bottom right"},
    {"load_game", "Load game"},
    {"save_game", "Save game"},
    {"combat_bot", "Combat bot"},
    {"autopilot", "Autopilot"},
    // Tab "Teleporter" (game/internal_menu.h adds its rows).
    {"tp_area", "Area"},
    {"tp_room", "Room"},
    {"tp_gear", "Equipment"},
    {"tp_carried", "As carried"},
    {"tp_new_game", "As in a new game"},
    {"tp_everything", "Everything"},
    {"tp_jump", "Jump"},
};

int flag(bool b) {
    return b ? 1 : 0;
}

}  // namespace

const std::vector<Entry>& settings_menu_entries() {
    static const std::vector<Entry> entries = [] {
        std::vector<Entry> all(std::begin(kEntries), std::end(kEntries));
        for (const Entry& e : re::perf::menu_entries("Graphics", "display")) all.push_back(e);
        return all;
    }();
    return entries;
}

void settings_to_menu(const Settings& s, Menu& m) {
    m.set("energy_always", flag(s.energy_always));
    m.set("auto_weapon", flag(s.auto_change_weapons));
    m.set("menu_auto_close", flag(s.menu_auto_close));
    m.set("dialogue", static_cast<int>(s.dialogue));
    m.set("left_hand_mouse", flag(s.left_hand_mouse));
    m.set("control_scheme", static_cast<int>(s.controls));
    m.set("save_anywhere", flag(s.save_anywhere));
    m.set("unlimited_party", flag(s.unlimited_party));
    m.set("brightness", s.brightness);
    m.set("fullscreen", flag(s.fullscreen));
    m.set("integer_scaling", flag(s.integer_scaling));
    m.set("blur_borders", flag(s.blur_borders));
    m.set("sfx_volume", s.sfx_volume);
    m.set("music_volume", s.music_volume);
    m.set("speech_volume", s.speech_volume);
    m.set("menu_key", s.menu_key);
    m.set(re::perf::kLevelKey, static_cast<int>(s.performance_display));
    m.set(re::perf::kCornerKey, static_cast<int>(s.performance_corner));
}

void settings_from_menu(const Menu& m, Settings& s) {
    s.energy_always = m.value("energy_always") != 0;
    s.auto_change_weapons = m.value("auto_weapon") != 0;
    s.menu_auto_close = m.value("menu_auto_close") != 0;
    s.dialogue = static_cast<Settings::Dialogue>(m.value("dialogue"));
    s.left_hand_mouse = m.value("left_hand_mouse") != 0;
    s.controls = static_cast<Settings::ControlScheme>(m.value("control_scheme"));
    s.save_anywhere = m.value("save_anywhere") != 0;
    s.unlimited_party = m.value("unlimited_party") != 0;
    s.brightness = m.value("brightness");
    s.fullscreen = m.value("fullscreen") != 0;
    s.integer_scaling = m.value("integer_scaling") != 0;
    s.blur_borders = m.value("blur_borders") != 0;
    s.sfx_volume = m.value("sfx_volume");
    s.music_volume = m.value("music_volume");
    s.speech_volume = m.value("speech_volume");
    s.menu_key = m.value("menu_key");
    s.performance_display = static_cast<re::perf::Level>(m.value(re::perf::kLevelKey));
    s.performance_corner = static_cast<re::perf::Corner>(m.value(re::perf::kCornerKey));
}

std::string menu_label(std::string_view id) {
    for (const Label& l : kLabels)
        if (id == l.id) return l.text;
    return std::string(id);
}

re::menu::Hooks settings_menu_hooks() {
    re::menu::Hooks h;
    h.label = [](std::string_view id) { return menu_label(id); };
    h.key_name = [](int vk) {
        const std::string name = key_name(vk);
        return name.empty() ? std::to_string(vk) : name;
    };
    h.key_code = [](std::string_view name) { return key_code(std::string(name)); };
    return h;
}

}  // namespace silver::game
