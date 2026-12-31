#include "silver_launcher.h"

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#else
#include <SDL.h>
#endif

#include <algorithm>

#include "game/key_bindings.h"
#include "game/settings.h"
#include "game_check.h"
#include "mods/mod_set.h"
#include "re/launcher/command.h"
#include "re/launcher/performance.h"

extern const unsigned char silver_title[], silver_lettering[], silver_spine[], silver_icon[];
extern const unsigned int silver_title_size, silver_lettering_size, silver_spine_size, silver_icon_size;

namespace silver::launcher {

using namespace re::launcher;
namespace ui = re::launcher::ui;

namespace {

#ifdef _WIN32
std::wstring widen(const std::string& s) {
    std::wstring out(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    if (!out.empty()) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &out[0], int(out.size()));
    return out;
}

std::string narrow(const std::wstring& s) {
    std::string out(size_t(WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr)),
                    '\0');
    if (!out.empty())
        WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), &out[0], int(out.size()), nullptr, nullptr);
    return out;
}
#else
std::wstring widen(const std::string& utf8) {
    std::wstring out;
    for (size_t at = 0; at < utf8.size();) out += static_cast<wchar_t>(ui::next_utf8(utf8, &at));
    return out;
}

std::string narrow(const std::wstring& w) {
    std::string out;
    for (const wchar_t c : w) ui::append_utf8(&out, static_cast<uint32_t>(c));
    return out;
}
#endif

// A game with one of these has no window, and after the launcher has closed only the task manager ends it (SIL-6035).
bool hides_the_game(const std::string& word) {
    return word == "-background" || word == "-headless";
}

// The start switches of re-silver.exe, one row each. Once switches (capture, input, autopilot, snapshot, speed) are for
// one start and never stored: the next start would repeat them.
struct DevSwitch {
    const char* sw = nullptr;
    const char* id = nullptr;  // -set ID=VALUE; the key in launcher.ini unless `key` says otherwise
    const char* group = nullptr;
    const char* label = nullptr;
    char kind = 'f';  // 'f' flag, 'v' value, 'l' one switch per word
    bool once = false;
    const char* key = nullptr;
};

constexpr const char* kRun = "Playthrough";
constexpr const char* kDev = "Developer";
constexpr const char* kStart = "Start state";

constexpr DevSwitch kDevSwitches[] = {
    {"-mute", "mute", kDev, "No sound", 'f'},
    {"-input", "input", kDev, "Input script or @file", 'v', true},
    {"-shot", "shot", kDev, "Screenshot .bmp", 'v', true},
    {"-shot-at", "shot_at", kDev, "Screenshot at second", 'v', true},
    {"-quit", "quit", kDev, "Quit after seconds", 'v', true},
    {"-shot-tick", "shot_tick", kDev, "Screenshot at tick", 'v', true},
    {"-quit-tick", "quit_tick", kDev, "Quit at tick", 'v', true},
    {"-speed", "speed", kDev, "Speed factor", 'v', true},
    {"-scale", "scale", kDev, "Window factor", 'v'},
    {"-controls", "start_controls", kDev, "classic/modern", 'v', false, "controls"},
    {"-sharp", "start_sharp", kDev, "Sharp figures 2 to 4", 'v', false, "sharp"},
    {"-output", "output", kDev, "gdi/d3d9", 'v'},
    {"-res", "res", kDev, "Resolution WxH", 'v'},
    {"-snapshot-tick", "snapshot_tick", kDev, "Snapshot at tick", 'v', true},
    {"-load", "load", kDev, "Load snapshot", 'v', true},
    {"-snapshot", "snapshot", kDev, "Write snapshot", 'v', true},
    {"-snapshot-dir", "snapshot_dir", kDev, "Snapshot per room, folder", 'v', true},
    {"-saves", "saves", kDev, "Savegame folder", 'v'},
    {"-ini", "ini", kDev, "Settings file", 'v'},
    {"-arrive", "arrive", kStart, "Arrive by exit", 'v'},
    {"-state", "state", kStart, "Room state", 'v'},
    {"-hero", "hero", kStart, "Companions", 'l'},
    {"-enemy", "enemy", kStart, "Enemies name:x,z", 'l'},
    {"-item", "item", kStart, "Give items", 'l'},
    {"-equip", "equip", kStart, "Equip items", 'l'},
    {"-gold", "gold", kStart, "Gold", 'v'},
    {"-drop", "drop", kStart, "Drop items", 'l'},
    {"-orbs", "orbs", kStart, "Orbs: all or 0,1", 'v'},
    {"-orb-level", "orb_level", kStart, "Orb level", 'v'},
    {"-magic-modern", "magic_modern", kStart, "Modern magic keys", 'f'},
    {"-showcase", "showcase", kRun, "Watch the playthrough", 'f', true},
    {"-showcase-sound", "showcase_sound", kRun, "with sound", 'f', true},
    {"-showcase-hold", "showcase_hold", kRun, "keep open", 'f', true},
    {"-showcase-window", "showcase_window", kRun, "Tile", 'v', true},
    {"-showcase-speed", "showcase_speed", kRun, "Speed", 'v', true},
    {"-showcase-record", "showcase_record", kRun, "Record MP4", 'v', true},
    {"-showcase-tempo", "showcase_tempo", kRun, "Video speed", 'v', true},
    {"-showcase-nomusic", "showcase_nomusic", kRun, "Video without music", 'f', true},
    {"-combat-bot", "combat_bot", kRun, "Combat autopilot for David", 'f', true},
    {"-autopilot", "autopilot", kRun, "Click through dialogues", 'f', true},
    {"-autopilot-seed", "autopilot_seed", kRun, "Random seed", 'v', true},
    {"-autopilot-from", "autopilot_from", kRun, "Run from section", 'v', true},
    {"-autopilot-to", "autopilot_to", kRun, "Run to section", 'v', true},
    {"-autopilot-saves", "autopilot_saves", kRun, "Section saves folder", 'v', true},
};

// Watching plays its own route: besides the folder only these go along, anything else is refused by the engine.
bool goes_with_showcase(const std::string& sw) {
    return sw == "-mute" || sw == "-shot" || sw == "-shot-tick" || sw == "-quit" || sw == "-quit-tick" ||
           sw.rfind("-autopilot-", 0) == 0 || sw.rfind("-showcase", 0) == 0;
}

// The line of "More switches" without the switches that are for one start only or hide the game.
std::string kept_switches(const std::string& line) {
    const std::vector<std::string> words = split_command_line(line);
    std::vector<std::string> kept;
    for (size_t i = 0; i < words.size(); ++i) {
        if (hides_the_game(words[i])) continue;
        const DevSwitch* once = nullptr;
        for (const DevSwitch& s : kDevSwitches)
            if (s.once && words[i] == s.sw) once = &s;
        if (!once)
            kept.push_back(words[i]);
        else if (once->kind != 'f')
            ++i;
    }
    return kept.size() == words.size() ? line : join_command_line(kept);
}

// One control per key of silver.ini: the key is the control's id, the section the one format_settings writes.
struct Setting {
    const char* key = nullptr;
    const char* label = nullptr;
    const char* group = nullptr;
    const char* section = nullptr;
};

Control& add_setting(Model& model, const char* page, Kind kind, const Setting& s) {
    return model.add(page, kind, s.key, s.label).in_group(s.group).stored("silver", s.section, s.key);
}

Control& add_flag(Model& model, const char* page, const Setting& s) {
    return add_setting(model, page, Kind::Check, s).with_words("yes", "no");
}

void add_game_page(Model& model) {
    model.add_page("game", "Game");
    add_flag(model, "game", {"skip_intro", "Skip the intro movies", "Start", "flow"})
        .with_default("yes")
        .with_help("Logo and intro. A click or Esc skips a running movie anyway.");
    add_flag(model, "game", {"original_mode", "Original mode", "Start", "flow"})
        .with_default("no")
        .with_help("No additions: saving at the chronicler only, intro, classic controls, no mods.");
    add_flag(model, "game", {"save_anywhere", "Allow saving anywhere", "Rules", "flow"})
        .with_default("yes")
        .with_help("The original saves at the chronicler only.");
    add_flag(model, "game", {"unlimited_party", "Unlimited party", "Rules", "flow"})
        .with_default("no")
        .with_help("The original: David and two companions.");
    add_flag(model, "game", {"cheats", "Cheats: teleporter for testers", "Rules", "flow"})
        .with_default("no")
        .with_help("Tab Teleporter in the in-game menu (F10): jump into every room. Never in original mode.");
    add_flag(model, "game", {"energy_bar_always", "Energy bars always visible", "Play", "options"})
        .with_default("yes")
        .with_help("Off: only in battles.");
    add_flag(model, "game",
             {"auto_weapon_change", "Change to the next ranged weapon when out of ammunition", "Play", "options"})
        .with_default("yes");
    add_flag(model, "game", {"menu_auto_close", "Close the pie menu after a selection", "Play", "options"})
        .with_default("yes");
    add_setting(model, "game", Kind::Choice, {"dialogue", "Dialogue", "Play", "options"})
        .with_choices({{"text", "Text"}, {"speech", "Speech"}, {"both", "Text and speech"}})
        .with_default("speech");
    add_setting(model, "game", Kind::Text, {"player_name", "Your name", "Co-op", "coop"})
        .with_default("Silver")
        .with_help("Co-op is opened and joined in the game itself: Co-op in the main menu.");
    add_setting(model, "game", Kind::Choice, {"player_figure", "Your figure as a guest", "Co-op", "coop"})
        .with_choices({{"0", "Cagen"}, {"1", "Chiaro"}, {"2", "Vivienne"}, {"3", "Jug"}, {"4", "Sekune"}})
        .with_default("0");
}

// "Automatic" and the screen's modes from 640x480.
std::vector<Choice> screen_sizes() {
    std::vector<std::pair<int, int>> modes;
#ifdef _WIN32
    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
        if (mode.dmPelsWidth >= 640 && mode.dmPelsHeight >= 480)
            modes.emplace_back(int(mode.dmPelsWidth), int(mode.dmPelsHeight));
#elif defined(__APPLE__)
    if (CFArrayRef all = CGDisplayCopyAllDisplayModes(CGMainDisplayID(), nullptr)) {
        for (CFIndex i = 0; i < CFArrayGetCount(all); ++i) {
            // The array hands out const pointers, the functions of a mode take none.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
            auto* const mode = static_cast<CGDisplayModeRef>(const_cast<void*>(CFArrayGetValueAtIndex(all, i)));
            const int w = static_cast<int>(CGDisplayModeGetWidth(mode)),
                      h = static_cast<int>(CGDisplayModeGetHeight(mode));
            if (w >= 640 && h >= 480) modes.emplace_back(w, h);
        }
        CFRelease(all);
    }
#else
    // The window of the launcher does not exist yet. Without a desktop only "Automatic" is left.
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) == 0) {
        for (int i = 0; i < SDL_GetNumDisplayModes(0); ++i) {
            SDL_DisplayMode mode = {};
            if (SDL_GetDisplayMode(0, i, &mode) == 0 && mode.w >= 640 && mode.h >= 480)
                modes.emplace_back(mode.w, mode.h);
        }
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
#endif
    std::sort(modes.begin(), modes.end());
    modes.erase(std::unique(modes.begin(), modes.end()), modes.end());
    std::vector<Choice> sizes{{"0x0", "Automatic"}};
    for (const auto& m : modes) {
        const std::string size = std::to_string(m.first) + "x" + std::to_string(m.second);
        sizes.push_back({size, size});
    }
    return sizes;
}

void add_window_settings(Model& model) {
    add_setting(model, "picture", Kind::Choice, {"window", "Window mode", "Window", "display"})
        .with_choices({{"windowed", "Window"},
                       {"borderless", "Borderless fullscreen"},
                       {"fullscreen", "Fullscreen (changes screen mode)"}})
        .with_default("windowed")
        .with_help("Alt+Enter switches window and fullscreen in the game and is saved.");
    add_setting(model, "picture", Kind::Choice, {"window_scale", "Window size", "Window", "display"})
        .with_choices({{"0", "Largest that fits"},
                       {"1", "1x (640 x 480)"},
                       {"2", "2x (1280 x 960)"},
                       {"3", "3x (1920 x 1440)"},
                       {"4", "4x"}})
        .with_default("0");
    Control& resolution = model.add("picture", Kind::Choice, "resolution", "Resolution")
                              .with_choices(screen_sizes())
                              .with_default("0x0")
                              .in_group("Window")
                              .stored_size("silver", "display", "width", "height")
                              .with_help("Window size and fullscreen mode, or type 2560x1080.");
    resolution.editable = true;
}

void add_rendering_settings(Model& model) {
    add_setting(model, "picture", Kind::Choice, {"sharp", "Sharp figures", "Rendering", "display"})
        .with_choices({{"off", "Off"}, {"auto", "Automatic"}, {"2", "2x"}, {"3", "3x"}, {"4", "4x"}})
        .with_default("off")
        .with_help("Characters at a higher resolution. Automatic follows the window height.");
    add_setting(model, "picture", Kind::Choice, {"renderer", "Output", "Rendering", "display"})
        .with_choices({{"gdi", "GDI"}, {"d3d9", "Direct3D 9"}})
        .with_default("gdi")
        .with_help("GDI works everywhere. With Direct3D 9 the graphics card scales and the borders are black.")
        .disabled_when([](const Model&) {
#ifdef _WIN32
            return std::string();
#else
            return std::string("Windows only. SDL draws on this system.");
#endif
        });
    add_setting(model, "picture", Kind::Choice, {"filter", "Scaling", "Rendering", "display"})
        .with_choices({{"pixel", "Sharp pixels"}, {"smooth", "Smooth"}})
        .with_default("pixel")
        .disabled_when([](const Model& m) {
            return m.value("renderer") == "d3d9" ? std::string() : std::string("Direct3D 9 only.");
        });
}

void add_picture_page(Model& model) {
    model.add_page("picture", "Picture");
    add_window_settings(model);
    add_setting(model, "picture", Kind::Choice, {"aspect", "Picture", "Screen", "display"})
        .with_choices({{"4:3", "4:3 (original)"},
                       {"16:9", "16:9: wide rooms show more"},
                       {"16:10", "16:10: wide rooms show more"}})
        .with_default("4:3");
    add_flag(model, "picture", {"integer_scale", "Scale by whole numbers only", "Screen", "display"})
        .with_default("yes")
        .with_help("Sharp pixels.");
    add_setting(model, "picture", Kind::Choice, {"borders", "Borders", "Screen", "display"})
        .with_choices({{"blur", "Blurred"}, {"black", "Black"}})
        .with_default("blur");
    add_setting(model, "picture", Kind::Slider, {"brightness", "Brightness", "Screen", "options"})
        .with_default("50")
        .with_range(0, 100, 5);
    add_rendering_settings(model);
    add_performance_display(model, "picture", "silver", "display");
}

void add_sound_page(Model& model) {
    model.add_page("sound", "Sound");
    for (const Setting& s :
         {Setting{"sfx_volume", "Effects", "Volume", "sound"}, Setting{"music_volume", "Music", "Volume", "sound"},
          Setting{"speech_volume", "Speech", "Volume", "sound"}})
        add_setting(model, "sound", Kind::Slider, s).with_default("100").with_range(0, 100, 5);
}

// One key per action of the engine.
void add_key_bindings(Model& model) {
    std::vector<std::string> names;
    for (int vk = 1; vk < 256; ++vk)
        if (game::bindable_key(vk)) names.push_back(game::binding_key_name(vk));
    const game::KeyBindings defaults;
    for (int i = 0; i < game::kKeyActionCount; ++i) {
        const auto action = game::KeyAction(i);
        const std::string key = game::action_ini_name(action);
        Control& c = model.add("controls", Kind::Keys, key, game::action_label(action, silver::ui::Lang::English))
                         .with_default(game::binding_key_name(defaults[action]))
                         .in_group("Keys")
                         .stored("silver", "controls", key);
        c.max_keys = 1;
        c.separator = " ";  // "," is the name of a key
        c.key_names = names;
    }
}

void add_controls_page(Model& model) {
    model.add_page("controls", "Controls");
    add_setting(model, "controls", Kind::Choice, {"controls", "Controls", "Scheme", "controls"})
        .with_choices({{"classic", "Classic"}, {"modern", "Modern"}})
        .with_default("classic")
        .with_help("Classic: Ctrl and mouse as in the manual. Modern: WASD and action keys.");
    std::vector<Choice> menu_keys;
    for (const int vk : game::menu_key_choices()) menu_keys.push_back({game::key_name(vk), game::key_name(vk)});
    add_setting(model, "controls", Kind::Choice, {"menu_key", "Menu key", "Scheme", "controls"})
        .with_choices(menu_keys)
        .with_default(game::key_name(game::kDefaultMenuKey))
        .with_help("Opens the in-game menu with the settings (Esc stays the game menu of the original).");
    add_flag(model, "controls", {"left_handed_mouse", "Left hand mouse", "Scheme", "options"})
        .with_default("no")
        .with_help("Swaps the mouse buttons.");
    add_key_bindings(model);
}

void add_switches(Model& model, const char* group) {
    for (const DevSwitch& s : kDevSwitches) {
        if (std::string(group) != s.group) continue;
        Control& c = model
                         .add("workshop", s.kind == 'f' ? Kind::Check : Kind::Text, s.id,
                              std::string(s.label) + " (" + s.sw + ")")
                         .in_group(group);
        if (s.kind == 'f')
            c.as_flag({s.sw});
        else
            c.as_switch(s.sw, s.kind == 'l' ? Form::Each : Form::Value);
        if (!s.once) c.stored("own", "launcher", s.key ? s.key : s.id);
        if (!goes_with_showcase(s.sw)) c.passed_when([](const Model& m) { return !m.checked("showcase"); });
    }
}

}  // namespace

bool valid_room(const std::string& room) {
    int slashes = 0;
    for (const char c : room) {
        const bool word = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (c == '/')
            ++slashes;
        else if (!word)
            return false;
    }
    return slashes == 1 && room.front() != '/' && room.back() != '/';
}

Info info() {
    return {"re-silver", "re-silver", SILVER_VERSION, "SILVER", {"re-silver", "silver"}};
}

ui::Theme theme() {
    ui::Theme t;
    t.dark = ui::rgb(0x1A243C);
    t.light = ui::rgb(0xEEF1F5);
    t.main = ui::rgb(0xC6CDD8);
    t.on_main = ui::rgb(0x1A243C);
    t.hot = ui::rgb(0xF2C14E);
    t.table = ui::rgb(0x17130D);
    t.play = ui::rgb(0xC41E24);
    t.on_play = ui::rgb(0xFFFFFF);
    ui::decode_png(silver_title, silver_title_size, &t.title);
    ui::decode_png(silver_lettering, silver_lettering_size, &t.lettering);
    ui::decode_png(silver_spine, silver_spine_size, &t.spine);
    ui::decode_png(silver_icon, silver_icon_size, &t.icon);
    t.name = "re-silver";
    t.folder_hint = "Choose the folder with silver.exe and the silver subfolder.";
    return t;
}

std::string View::key_name(const ui::KeyInput& input) const {
    const std::string name = input.code ? game::binding_key_name(input.code) : std::string();
    return name.empty() ? input.name : name;
}

void Launcher::declare() {
    texts.language = "en";  // the labels of this game have no other language, a mix of two reads badly
    // silver.ini lies beside the program, where the engine reads it; unattended runs neither read nor write it.
    IniSpec silver_ini{"silver", "silver.ini"};
    silver_ini.beside_only = true;
    add_ini(silver_ini);
    IniSpec own{"own", "launcher.ini"};
    own.beside_only = true;
    own.read_unattended = true;  // the game folder the setup stored
    add_ini(own);
    // The game reads launcher.ini with the profile functions of Windows: without a UTF-16 mark umlauts break.
#ifdef _WIN32
    if (!background()) setup::make_unicode_ini(widen(join_path(dir(), "launcher.ini")), setup::IniUse::Read);
#endif

    model.add("", Kind::Path, "game_dir", "Silver folder").stored("own", "launcher", "game").as_switch("-data");
    add_game_page(model);
    add_picture_page(model);
    add_sound_page(model);
    add_controls_page(model);
    declare_mods();
    declare_workshop();
}

void Launcher::declare_mods() {
    model.add_page("mods", "Mods");
    const std::string mods_dir = join_path(dir(), "mods");
    use_mods(mods_dir, mods::kEngineVersion, mods::kLuaApiVersion);
    model.add("mods", Kind::List, "mods", "Load order")
        .with_help("The upper one wins. Put mod folders (docs/modding.md) into " + mods_dir + " and press Reload.")
        .disabled_when([](const Model& m) {
            return m.checked("original_mode")
                       ? std::string("Original mode is on (Game page): no mods are loaded, the list does not apply.")
                       : std::string();
        });
    model.add("mods", Kind::Button, "reload_mods", "Reload");
}

void Launcher::declare_workshop() {
    // Not flagged as a developer page: anvil would then read none of its stored switches back.
    model.add_page("workshop", "Workshop");
    add_switches(model, kDev);
    model.add("workshop", Kind::Text, "extra", "More switches")
        .in_group(kDev)
        .with_help("Capture, input, autopilot, snapshot and speed switches are not saved.")
        .stored("own", "launcher", "extra");  // appended by arguments()
    add_flag(model, "workshop", {"developer_tabs", "Developer tabs in the in-game menu", kDev, "flow"})
        .with_default("no")
        .with_help("Never in original mode.");
    model.add("workshop", Kind::Text, "room", "Room area/name (-game)")
        .in_group(kStart)
        .stored("own", "launcher", "room")
        .with_check([this](const Model&, const std::string& v) {
            return v.empty() || valid_room(v) ? std::string() : tr("The start room must look like gno/boilarea.");
        });
    model.add("workshop", Kind::Check, "new_game", "Start in the game, without menus (-game)")
        .in_group(kStart)
        .stored("own", "launcher", "new_game");
    add_switches(model, kStart);
    add_switches(model, kRun);
}

void Launcher::loaded() {
    Control* extra = model.find("extra");
    extra->value = kept_switches(extra->value);
}

void Launcher::pressed(const std::string& id, Progress&) {
    if (id != "reload_mods") return;
    mods.scan(mods.dir());  // keeps unsaved ticks and order
    view().refresh();
}

std::vector<std::string> Launcher::arguments() {
    std::vector<std::string> out = model.arguments();  // -data, then the switches in page order
    const bool show = model.checked("showcase");
    if (!show) {
        // A settings file named to the launcher is the game's too, so that it starts with what was chosen here.
        if (!switches().ini.empty() && model.value("ini").empty()) out.insert(out.end(), {"-ini", switches().ini});
        // "More switches" come last: the engine takes the later one, so a typed switch beats the field.
        for (std::string& word : split_command_line(model.value("extra"))) out.push_back(std::move(word));
    }
    out.erase(std::remove_if(out.begin(), out.end(), hides_the_game), out.end());
    if (show) return out;
    const std::string room = model.find("room")->normalized();
    std::vector<std::string> start{model.checked("new_game") ? "-game" : "-shell"};
    if (valid_room(room)) start = {"-game", room};
    out.insert(out.begin(), start.begin(), start.end());
    return out;
}

bool Launcher::save() {
    // A portable copy has no launcher.ini yet: it starts as UTF-16, which the game's profile functions read.
#ifdef _WIN32
    if (!background()) setup::make_unicode_ini(widen(join_path(dir(), "launcher.ini")), setup::IniUse::Write);
#endif
    return re::launcher::Launcher::save();
}

// silver.ini is read and written by the engine's own functions: its old key names, clamping and canonical spelling
// apply here as in the game, and a control reads what format_settings writes.
std::optional<std::string> Launcher::read_value(const Control& control, const IniFile& ini, const IniRef& ref) {
    if (ref.ini != "silver") return re::launcher::Launcher::read_value(control, ini, ref);
    IniFile canonical;
    canonical.parse(game::format_settings(game::parse_settings(ini.text())));
    return canonical.get(ref.section, ref.key);
}

bool Launcher::write_value(const Control& control, IniFile& ini, const std::string& ini_id) {
    std::string value = control.normalized();
    if (ini_id != "silver") {
        if (control.id != "extra") return re::launcher::Launcher::write_value(control, ini, ini_id);
        return ini.set("launcher", "extra", kept_switches(value));
    }
    std::string lines;
    if (control.size_pair) {
        int width = 0, height = 0;
        parse_size(value, &width, &height);  // anything else is "automatic": 0 and 0
        lines = "width=" + std::to_string(width) + "\r\nheight=" + std::to_string(height);
    } else {
        if (control.kind == Kind::Keys && value.empty()) value = "none";
        lines = control.ini[0].key + "=" + value;
    }
    // The last line of a key wins.
    ini.parse(game::format_settings(game::parse_settings(ini.text() + "\r\n" + lines + "\r\n")));
    return true;
}

std::vector<std::string> Launcher::folder_candidates() {
#ifdef _WIN32
    return {narrow(setup::find_gog_dir())};
#else
    return {};  // the folder of the launcher itself is always looked at
#endif
}

FolderState Launcher::check_folder(const std::string& folder) {
    if (folder.empty()) return re::launcher::Launcher::check_folder(folder);
    const setup::GameCheck c = setup::check_game_dir(widen(folder));
    if (c.state == setup::GameState::Missing)
        return {false, Severity::Error, tr("Not a Silver folder (missing: %1).", {narrow(c.missing)})};
    if (c.state == setup::GameState::Known) return {true, Severity::Ok, tr("Found: %1.", {narrow(c.version)})};
    return {true, Severity::Warning, tr("Silver data found, version not known to re-silver.")};
}

std::vector<ModConflict> Launcher::mod_conflicts() {
    std::vector<mods::LoadLine> lines;
    for (const Mod& m : mods.list())
        if (m.exists) lines.push_back({m.folder, m.enabled});
    std::vector<ModConflict> out;
    const auto set = mods::ModSet::build(mods.dir(), lines);  // conflicts() is a reference into it
    for (const mods::ModConflict& c : set->conflicts())
        out.push_back({c.file, c.winner, c.loser});  // only what the engine really replaces
    return out;
}

}  // namespace silver::launcher
