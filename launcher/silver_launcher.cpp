#include "silver_launcher.h"

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#else
#include <SDL.h>
#endif

#include <algorithm>

#include "core/player_files.h"
#include "game/key_bindings.h"
#include "game/settings.h"
#include "game_check.h"
#include "mods/mod_set.h"
#include "re/launcher/performance.h"
#include "re/launcher/standard.h"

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
    add_standard_page(model, "game");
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
    add_standard_page(model, "picture");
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
    add_standard_page(model, "sound");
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
    add_standard_page(model, "controls");
    add_setting(model, "controls", Kind::Choice, {"controls", "Controls", "Scheme", "controls"})
        .with_choices({{"classic", "Classic"}, {"modern", "Modern"}})
        .with_default("classic")
        .with_help("Classic: Ctrl and mouse as in the manual. Modern: WASD, the mouse strikes and blocks.");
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

}  // namespace

Info info() {
    return {kPlayerAppId, "re-silver", SILVER_VERSION, "SILVER", {"re-silver", "silver"}};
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
    const PlayerFiles files = player_files(dir());
    // An absolute path keeps an old user log from shadowing the new portable log.
    info.log_file = files.log();
    add_ini({"silver", kSettingsFile});
    IniSpec own{"own", kLauncherSettingsFile};
    own.read_unattended = true;  // the game folder the setup stored
    add_ini(own);
#ifdef _WIN32
    if (!background()) setup::upgrade_ansi_ini(widen(ini_path(own)));
#endif

    model.add("", Kind::Path, "game_dir", "Silver folder").stored("own", "launcher", "game").as_switch("-data");
    add_game_page(model);
    add_picture_page(model);
    add_sound_page(model);
    add_controls_page(model);
    declare_mods(files.mods());
}

void Launcher::declare_mods(const std::string& mods_dir) {
    add_standard_page(model, "mods");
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

void Launcher::pressed(const std::string& id, Progress&) {
    if (id != "reload_mods") return;
    mods.scan(mods.dir());  // keeps unsaved ticks and order
    view().refresh();
}

std::vector<std::string> Launcher::arguments() {
    auto out = model.arguments();
    // Showcase has its own parser and accepts neither -shell nor -ini.
    for (const auto& setting : switches().set)
        if (setting.first == "-showcase") return out;
    out.insert(out.begin(), "-shell");
    if (!switches().ini.empty()) out.insert(out.end(), {"-ini", switches().ini});
    return out;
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
    if (ini_id != "silver") return re::launcher::Launcher::write_value(control, ini, ini_id);
    std::string value = control.normalized();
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
