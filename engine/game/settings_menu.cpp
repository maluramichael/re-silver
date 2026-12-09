#include "game/settings_menu.h"

#include <iterator>

#include "game/key_names.h"
#include "game/settings.h"

namespace silver::game {

namespace {

using re::menu::Entry;
using re::menu::Kind;
using re::menu::Menu;

constexpr const char* kDialogueNames[] = {"text", "sprache", "beides"};
constexpr const char* kControlNames[] = {"klassisch", "modern"};

constexpr int kVolumeStep = 10;
constexpr int kBrightnessStep = 5;

// Reihenfolge: je Reiter von oben nach unten.
constexpr Entry kEntries[] = {
    {"energy_always", "Game", Kind::Toggle, "optionen", "energieanzeige_immer", 1},
    {"auto_weapon", "Game", Kind::Toggle, "optionen", "waffenwechsel_automatisch", 1},
    {"menu_auto_close", "Game", Kind::Toggle, "optionen", "menue_auto_schliessen", 0},
    {"dialogue", "Game", Kind::Choice, "optionen", "dialog", 2, 0, 2, 1, kDialogueNames},
    {"left_hand_mouse", "Game", Kind::Toggle, "optionen", "linkshaender_maus", 0},
    {"control_scheme", "Game", Kind::Choice, "steuerung", "steuerung", 0, 0, 1, 1, kControlNames},
    {"save_anywhere", "Game", Kind::Toggle, "ablauf", "speichern_ueberall", 1},
    {"brightness", "Graphics", Kind::Number, "optionen", "helligkeit", 50, 0, 100, kBrightnessStep},
    {"fullscreen", "Graphics", Kind::Toggle, "anzeige", "vollbild", 0},
    {"integer_scaling", "Graphics", Kind::Toggle, "anzeige", "skalierung", 1},
    {"blur_borders", "Graphics", Kind::Toggle, "anzeige", "raender", 1},
    {"sfx_volume", "Sound", Kind::Number, "ton", "lautstaerke_effekte", 100, 0, 100, kVolumeStep},
    {"music_volume", "Sound", Kind::Number, "ton", "lautstaerke_musik", 100, 0, 100, kVolumeStep},
    {"speech_volume", "Sound", Kind::Number, "ton", "lautstaerke_sprache", 100, 0, 100, kVolumeStep},
    {"menu_key", "Controls", Kind::Key, "steuerung", "menuetaste", kDefaultMenuKey},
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
    {"sprache", "Speech"},
    {"beides", "Text and speech"},
    {"left_hand_mouse", "Left hand mouse"},
    {"control_scheme", "Control scheme"},
    {"klassisch", "Classic"},
    {"modern", "Modern"},
    {"save_anywhere", "Save anywhere"},
    {"brightness", "Brightness"},
    {"fullscreen", "Fullscreen"},
    {"integer_scaling", "Whole-number scaling"},
    {"blur_borders", "Blurred borders"},
    {"sfx_volume", "Effects"},
    {"music_volume", "Music"},
    {"speech_volume", "Speech"},
    {"menu_key", "Menu key"},
    {"load_game", "Load game"},
    {"save_game", "Save game"},
    {"combat_bot", "Combat bot"},
    {"autopilot", "Autopilot"},
};

int flag(bool b) {
    return b ? 1 : 0;
}

}  // namespace

const std::vector<Entry>& settings_menu_entries() {
    static const std::vector<Entry> entries(std::begin(kEntries), std::end(kEntries));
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
    m.set("brightness", s.brightness);
    m.set("fullscreen", flag(s.fullscreen));
    m.set("integer_scaling", flag(s.integer_scaling));
    m.set("blur_borders", flag(s.blur_borders));
    m.set("sfx_volume", s.sfx_volume);
    m.set("music_volume", s.music_volume);
    m.set("speech_volume", s.speech_volume);
    m.set("menu_key", s.menu_key);
}

void settings_from_menu(const Menu& m, Settings& s) {
    s.energy_always = m.value("energy_always") != 0;
    s.auto_change_weapons = m.value("auto_weapon") != 0;
    s.menu_auto_close = m.value("menu_auto_close") != 0;
    s.dialogue = static_cast<Settings::Dialogue>(m.value("dialogue"));
    s.left_hand_mouse = m.value("left_hand_mouse") != 0;
    s.controls = static_cast<Settings::ControlScheme>(m.value("control_scheme"));
    s.save_anywhere = m.value("save_anywhere") != 0;
    s.brightness = m.value("brightness");
    s.fullscreen = m.value("fullscreen") != 0;
    s.integer_scaling = m.value("integer_scaling") != 0;
    s.blur_borders = m.value("blur_borders") != 0;
    s.sfx_volume = m.value("sfx_volume");
    s.music_volume = m.value("music_volume");
    s.speech_volume = m.value("speech_volume");
    s.menu_key = m.value("menu_key");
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
