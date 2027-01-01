#include "game/settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <sstream>
#include <vector>

#include "audio/audio_device.h"
#include "core/file.h"
#include "core/player_files.h"
#include "ui/main_menu.h"

namespace silver::game {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

bool parse_int(const std::string& v, int& out) {
    if (v.empty()) return false;
    char* end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 10);
    if (!end || *end != 0) return false;
    out = int(n);
    return true;
}

bool parse_bool(const std::string& v, bool& out) {
    const std::string l = lower(v);
    if (l == "1" || l == "ja" || l == "ein" || l == "an" || l == "true" || l == "on" || l == "yes") {
        out = true;
        return true;
    }
    if (l == "0" || l == "nein" || l == "aus" || l == "false" || l == "off" || l == "no") {
        out = false;
        return true;
    }
    return false;
}

const char* dialogue_name(Settings::Dialogue d) {
    switch (d) {
        case Settings::Dialogue::Text:
            return "text";
        case Settings::Dialogue::Speech:
            return "speech";
        case Settings::Dialogue::Both:
            return "both";
    }
    return "both";
}

const char* aspect_name(Settings::Aspect a) {
    switch (a) {
        case Settings::Aspect::Classic4x3:
            return "4:3";
        case Settings::Aspect::Wide16x9:
            return "16:9";
        case Settings::Aspect::Wide16x10:
            return "16:10";
    }
    return "4:3";
}

const char* filter_name(Settings::Filter f) {
    switch (f) {
        case Settings::Filter::Pixel:
            return "pixel";
        case Settings::Filter::Smooth:
            return "smooth";
        case Settings::Filter::Edge:
            return "edge";
    }
    return "pixel";
}

// Schlüssel bis 0.12.2 und ihr heutiger Name. Werte dürfen weiter deutsch sein.
struct Renamed {
    const char* old;
    const char* now;
};
constexpr Renamed kRenamed[] = {
    {"helligkeit", "brightness"},
    {"menue_auto_schliessen", "menu_auto_close"},
    {"energieanzeige_immer", "energy_bar_always"},
    {"waffenwechsel_automatisch", "auto_weapon_change"},
    {"dialog", "dialogue"},
    {"linkshaender_maus", "left_handed_mouse"},
    {"lautstaerke_effekte", "sfx_volume"},
    {"lautstaerke_musik", "music_volume"},
    {"lautstaerke_sprache", "speech_volume"},
    {"skipintro", "skip_intro"},
    {"originalmodus", "original_mode"},
    {"speichern_ueberall", "save_anywhere"},
    {"entwicklerreiter", "developer_tabs"},
    {"steuerung", "controls"},
    {"menuetaste", "menu_key"},
    {"fenster_faktor", "window_scale"},
    {"vollbild", "fullscreen"},  // nur noch gelesen: heute window=
    {"vollbild_exklusiv", "fullscreen_exclusive"},
    {"skalierung", "integer_scale"},
    {"raender", "borders"},
    {"seitenverhaeltnis", "aspect"},
    {"scharf", "sharp"},
    {"ausgabe", "renderer"},
};

struct IniLine {
    int no = 0;
    std::string key, name, val;  // key: heutiger Name, name: wie in der Datei
};

// "key_<aktion>=<name>": setzt die Belegung; false, wenn der Schlüssel keine Aktion benennt. "none" löst die Taste.
bool parse_key_binding(KeyBindings& keys, const std::string& key, const std::string& val, bool& ok) {
    for (int i = 0; i < kKeyActionCount; ++i) {
        if (key != action_ini_name(KeyAction(i))) continue;
        const bool none = lower(val) == "none" || lower(val) == "keine";
        const int vk = none ? 0 : binding_key_code(val);
        ok = vk != 0 || none;
        if (ok) keys.vk[i] = vk;
        return true;
    }
    return false;
}

// A silver.ini from before these actions does not name them. Their default gives way to a key that the file has on
// another action, so no key of an older file gets a second job (release 0.16.0 does not know any of the four).
void yield_new_defaults(KeyBindings& keys, const std::vector<IniLine>& lines) {
    for (const KeyAction a : {KeyAction::RingMenu, KeyAction::NextTarget, KeyAction::CastTarget, KeyAction::CastArea}) {
        const std::string name = action_ini_name(a);
        if (std::any_of(lines.begin(), lines.end(), [&](const IniLine& l) { return l.key == name; })) continue;
        for (int i = 0; i < kKeyActionCount; ++i)
            if (i != int(a) && keys.vk[i] == keys[a]) keys.vk[int(a)] = 0;
    }
}

}  // namespace

bool Settings::operator==(const Settings& o) const {
    return brightness == o.brightness && menu_auto_close == o.menu_auto_close && energy_always == o.energy_always &&
           auto_change_weapons == o.auto_change_weapons && dialogue == o.dialogue &&
           left_hand_mouse == o.left_hand_mouse && sfx_volume == o.sfx_volume && music_volume == o.music_volume &&
           speech_volume == o.speech_volume && skip_intro == o.skip_intro && unlimited_party == o.unlimited_party &&
           save_anywhere == o.save_anywhere && controls == o.controls && menu_key == o.menu_key && keys == o.keys &&
           developer_tabs == o.developer_tabs && cheats == o.cheats && original_mode == o.original_mode &&
           window_scale == o.window_scale && fullscreen == o.fullscreen &&
           fullscreen_exclusive == o.fullscreen_exclusive && integer_scaling == o.integer_scaling &&
           blur_borders == o.blur_borders && output_width == o.output_width && output_height == o.output_height &&
           aspect == o.aspect && filter == o.filter && sharp == o.sharp && direct3d == o.direct3d &&
           performance_display == o.performance_display && performance_corner == o.performance_corner &&
           player_name == o.player_name && player_figure == o.player_figure;
}

namespace {

// The yes/no keys of [flow]; nullptr: not one of them.
bool* flow_flag(Settings& s, const std::string& key) {
    const std::pair<const char*, bool*> flags[] = {
        {"skip_intro", &s.skip_intro},           {"original_mode", &s.original_mode},
        {"unlimited_party", &s.unlimited_party}, {"save_anywhere", &s.save_anywhere},
        {"developer_tabs", &s.developer_tabs},   {"cheats", &s.cheats},
    };
    for (const auto& f : flags)
        if (key == f.first) return f.second;
    return nullptr;
}

}  // namespace

Settings parse_settings(const std::string& text, std::vector<std::string>* warnings) {
    Settings s;
    auto warn = [&](const std::string& w) {
        if (warnings) warnings->push_back(w);
    };
    std::vector<IniLine> old_lines, lines;
    std::stringstream ss(text);
    std::string line;
    int line_no = 0;
    while (std::getline(ss, line)) {
        ++line_no;
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            warn("Zeile " + std::to_string(line_no) + ": kein '='");
            continue;
        }
        IniLine l;
        l.no = line_no;
        l.name = lower(trim(line.substr(0, eq)));
        l.key = l.name;
        l.val = trim(line.substr(eq + 1));
        for (const Renamed& r : kRenamed)
            if (l.name == r.old) l.key = r.now;
        for (int i = 0; i < kKeyActionCount; ++i)
            if (l.name == action_old_ini_name(KeyAction(i))) l.key = action_ini_name(KeyAction(i));
        (l.key == l.name ? lines : old_lines).push_back(l);
    }
    lines.insert(lines.begin(), old_lines.begin(), old_lines.end());
    for (const IniLine& l : lines) {
        const std::string& key = l.key;
        const std::string& val = l.val;
        int n = 0;
        bool b = false;
        bool ok = true;
        auto set_int = [&](int& field, int lo, int hi) {
            ok = parse_int(val, n);
            if (ok) field = std::max(lo, std::min(hi, n));
        };
        auto set_bool = [&](bool& field) {
            ok = parse_bool(val, b);
            if (ok) field = b;
        };
        if (key == "brightness")
            set_int(s.brightness, 0, 100);
        else if (key == "menu_auto_close")
            set_bool(s.menu_auto_close);
        else if (key == "energy_bar_always")
            set_bool(s.energy_always);
        else if (key == "auto_weapon_change")
            set_bool(s.auto_change_weapons);
        else if (key == "dialogue") {
            const std::string v = lower(val);
            if (v == "text")
                s.dialogue = Settings::Dialogue::Text;
            else if (v == "speech" || v == "sprache")
                s.dialogue = Settings::Dialogue::Speech;
            else if (v == "both" || v == "beides")
                s.dialogue = Settings::Dialogue::Both;
            else
                ok = false;
        } else if (key == "left_handed_mouse")
            set_bool(s.left_hand_mouse);
        else if (key == "sfx_volume")
            set_int(s.sfx_volume, 0, 100);
        else if (key == "music_volume")
            set_int(s.music_volume, 0, 100);
        else if (key == "speech_volume")
            set_int(s.speech_volume, 0, 100);
        else if (key == "intro") {
        }  // alter Schlüssel (play_intro, umgekehrt): ignoriert, gilt skip_intro
        else if (bool* flag = flow_flag(s, key))
            set_bool(*flag);
        else if (key == "controls") {
            const std::string v = lower(val);
            if (v == "classic" || v == "klassisch")
                s.controls = Settings::ControlScheme::Classic;
            else if (v == "modern")
                s.controls = Settings::ControlScheme::Modern;
            else
                ok = false;
        } else if (key == "menu_key") {
            const int vk = key_code(val);
            ok = vk >= 0;
            if (ok) s.menu_key = vk;
        } else if (key == "window_scale")
            set_int(s.window_scale, 0, 8);
        else if (key == "window") {
            const std::string v = lower(val);
            if (v == "windowed")
                s.fullscreen = false;  // fullscreen_exclusive bleibt: Alt+Enter wählt danach
            else if (v == "borderless")
                s.fullscreen = true, s.fullscreen_exclusive = false;
            else if (v == "fullscreen")
                s.fullscreen = true, s.fullscreen_exclusive = true;
            else
                ok = false;
        } else if (key == "fullscreen")
            set_bool(s.fullscreen);
        else if (key == "fullscreen_exclusive")
            set_bool(s.fullscreen_exclusive);
        else if (key == "integer_scale") {
            const std::string v = lower(val);
            if (v == "ganzzahlig")
                s.integer_scaling = true;
            else if (v == "einpassen")
                s.integer_scaling = false;
            else
                set_bool(s.integer_scaling);
        } else if (key == "borders") {
            const std::string v = lower(val);
            if (v == "blur" || v == "unscharf")
                s.blur_borders = true;
            else if (v == "black" || v == "schwarz")
                s.blur_borders = false;
            else
                ok = false;
        } else if (key == "width") {
            set_int(s.output_width, 0, 7680);
            if (s.output_width > 0) s.output_width = std::max(320, s.output_width);
        } else if (key == "height") {
            set_int(s.output_height, 0, 4320);
            if (s.output_height > 0) s.output_height = std::max(240, s.output_height);
        } else if (key == "aufloesung") {
        }  // bis 0.12.2 immer als 640x480 geschrieben und ohne Wirkung: nicht übernehmen
        else if (key == "aspect") {
            if (val == "4:3")
                s.aspect = Settings::Aspect::Classic4x3;
            else if (val == "16:9")
                s.aspect = Settings::Aspect::Wide16x9;
            else if (val == "16:10")
                s.aspect = Settings::Aspect::Wide16x10;
            else
                ok = false;
        } else if (key == "sharp") {
            const std::string v = lower(val);
            if (v == "off" || v == "aus")
                s.sharp = 1;
            else if (v == "auto")
                s.sharp = 0;
            else if (v == "2" || v == "3" || v == "4")
                s.sharp = v[0] - '0';
            else
                ok = false;
        } else if (key == "renderer") {
            const std::string v = lower(val);
            if (v == "gdi")
                s.direct3d = false;
            else if (v == "d3d9")
                s.direct3d = true;
            else
                ok = false;
        } else if (key == "filter") {
            const std::string v = lower(val);
            if (v == "pixel")
                s.filter = Settings::Filter::Pixel;
            else if (v == "smooth" || v == "glatt")
                s.filter = Settings::Filter::Smooth;
            else if (v == "edge" || v == "kanten")
                s.filter = Settings::Filter::Edge;
            else
                ok = false;
        } else if (key == "performance_display") {
            s.performance_display = re::perf::level_from(lower(val));
            ok = lower(val) == re::perf::kLevelNames[static_cast<int>(s.performance_display)];
        } else if (key == "performance_corner") {
            s.performance_corner = re::perf::corner_from(lower(val));
            ok = lower(val) == re::perf::kCornerNames[static_cast<int>(s.performance_corner)];
        } else if (key == "player_name") {
            s.player_name = val.substr(0, Settings::kLongestPlayerName);
        } else if (key == "player_figure") {
            set_int(s.player_figure, 0, Settings::kPlayerFigures - 1);
        } else if (parse_key_binding(s.keys, key, val, ok)) {
            // Tastenbelegung, Wert geprüft
        } else {
            warn("Zeile " + std::to_string(l.no) + ": unbekannter Schlüssel " + l.name);
            continue;
        }
        if (!ok) {
            std::string msg = "Zeile " + std::to_string(l.no) + ": Wert '";
            msg += val;
            msg += "' für ";
            msg += l.name;
            msg += " nicht lesbar";
            warn(msg);
        }
    }
    yield_new_defaults(s.keys, lines);
    return s;
}

bool parse_resolution(const std::string& v, int& w, int& h) {
    const size_t x = v.find_first_of("xX");
    int a = 0, b = 0;
    if (x == std::string::npos || !parse_int(trim(v.substr(0, x)), a) || !parse_int(trim(v.substr(x + 1)), b) ||
        a < 320 || b < 240 || a > 7680 || b > 4320)
        return false;
    w = a, h = b;
    return true;
}

bool skip_startup_movies(const Settings& s, bool force_skip, bool force_play) {
    return force_play ? false : force_skip || s.intro_skipped();
}

namespace {

const char* yes_no(bool v) {
    return v ? "yes" : "no";
}

void write_flow(std::ostringstream& o, const Settings& s) {
    o << "[flow]\r\n";
    o << "skip_intro=" << yes_no(s.skip_intro) << "\r\n";
    o << "original_mode=" << yes_no(s.original_mode) << "\r\n";
    o << "save_anywhere=" << yes_no(s.save_anywhere) << "\r\nunlimited_party=" << yes_no(s.unlimited_party) << "\r\n";
    o << "; developer_tabs=yes: Reiter für Entwickler im internen Menü (nie im Original-Modus)\r\n";
    o << "developer_tabs=" << yes_no(s.developer_tabs) << "\r\n";
    o << "; cheats=yes: Teleporter in jeden Raum im internen Menü, für Tester (nie im Original-Modus)\r\n";
    o << "cheats=" << yes_no(s.cheats) << "\r\n";
}

void write_coop(std::ostringstream& o, const Settings& s) {
    o << "[coop]\r\n; player_figure=0..4: Cagen, Chiaro, Vivienne, Jug, Sekune\r\n";
    o << "player_name=" << s.player_name << "\r\n";
    o << "player_figure=" << s.player_figure << "\r\n";
}

}  // namespace

std::string format_settings(const Settings& s) {
    std::ostringstream o;
    auto yn = [](bool v) { return v ? "yes" : "no"; };
    o << "; silver.ini: Einstellungen von re-silver (docs/module-ablauf.md). Wird bei jeder Änderung neu "
         "geschrieben.\r\n";
    o << "[options]\r\n";
    o << "brightness=" << s.brightness << "\r\n";
    o << "menu_auto_close=" << yn(s.menu_auto_close) << "\r\n";
    o << "energy_bar_always=" << yn(s.energy_always) << "\r\n";
    o << "auto_weapon_change=" << yn(s.auto_change_weapons) << "\r\n";
    o << "dialogue=" << dialogue_name(s.dialogue) << "\r\n";
    o << "left_handed_mouse=" << yn(s.left_hand_mouse) << "\r\n";
    o << "[sound]\r\n";
    o << "sfx_volume=" << s.sfx_volume << "\r\n";
    o << "music_volume=" << s.music_volume << "\r\n";
    o << "speech_volume=" << s.speech_volume << "\r\n";
    write_flow(o, s);
    o << "[controls]\r\n";
    o << "controls=" << (s.controls == Settings::ControlScheme::Modern ? "modern" : "classic") << "\r\n";
    o << "; menu_key: Taste des internen Menüs (F4, F9 bis F12, Insert, Home, End, Pause)\r\n";
    o << "menu_key=" << key_name(s.menu_key) << "\r\n";
    o << "; key_*: Belegung der Tasten (Optionen > Tastatur konfigurieren), Name wie A, 5, F6, Space, Tab, Up; none "
         "= frei\r\n";
    for (int i = 0; i < kKeyActionCount; ++i) {
        const std::string name = binding_key_name(s.keys.vk[i]);
        o << action_ini_name(KeyAction(i)) << "=" << (name.empty() ? "none" : name) << "\r\n";
    }
    o << "[display]\r\n";
    o << "; window=windowed|borderless|fullscreen (fullscreen stellt den Bildschirmmodus auf 640x480 mal ganzer "
         "Faktor um). Alt+Enter schaltet um.\r\n";
    o << "window=" << (!s.fullscreen ? "windowed" : s.fullscreen_exclusive ? "fullscreen" : "borderless") << "\r\n";
    // Im Fenster nur, wenn Alt+Enter in den Bildschirmmodus statt randlos wechseln soll.
    if (!s.fullscreen && s.fullscreen_exclusive) o << "fullscreen_exclusive=yes\r\n";
    o << "; window_scale=0: größter Faktor, der auf den Bildschirm passt\r\n";
    o << "window_scale=" << s.window_scale << "\r\n";
    o << "; integer_scale=yes|no, borders=blur|black\r\n";
    o << "integer_scale=" << yn(s.integer_scaling) << "\r\n";
    o << "borders=" << (s.blur_borders ? "blur" : "black") << "\r\n";
    o << "; width, height: Fenstergröße und Bildschirmmodus des exklusiven Vollbilds, 0 = automatisch\r\n";
    o << "width=" << s.output_width << "\r\n";
    o << "height=" << s.output_height << "\r\n";
    o << "aspect=" << aspect_name(s.aspect) << "\r\n";
    o << "; sharp=off|auto|2|3|4: Figuren in 2- bis 4-facher Auflösung rastern statt vergrößern (nie im "
         "Original-Modus)\r\n";
    o << "sharp="
      << (s.sharp == 0  ? std::string("auto")
          : s.sharp > 1 ? std::to_string(s.sharp)
                        : std::string("off"))
      << "\r\n";
    o << "; renderer=gdi|d3d9: Direct3D 9 skaliert auf der Grafikkarte (ohne Gerät bleibt es bei GDI); "
         "filter=pixel|smooth\r\n";
    o << "renderer=" << (s.direct3d ? "d3d9" : "gdi") << "\r\n";
    o << "filter=" << filter_name(s.filter) << "\r\n";
    o << "; performance_display=off|small|detailed (Ctrl+F11), performance_corner=top_left|top_right|bottom_left|"
         "bottom_right\r\n";
    o << "performance_display=" << re::perf::kLevelNames[static_cast<int>(s.performance_display)] << "\r\n";
    o << "performance_corner=" << re::perf::kCornerNames[static_cast<int>(s.performance_corner)] << "\r\n";
    write_coop(o, s);
    return o.str();
}

Settings load_settings(const std::string& path, std::vector<std::string>* warnings) {
    if (!file_exists(path)) return Settings();
    std::vector<uint8_t> b = read_file(path);
    return parse_settings(std::string(b.begin(), b.end()), warnings);
}

void save_settings(const std::string& path, const Settings& s) {
    const std::string t = format_settings(s);
    write_file(path, std::vector<uint8_t>(t.begin(), t.end()));
}

std::string default_settings_path() {
    const std::string dir = executable_dir();
    const std::string existing = re::data_file(kPlayerAppId, dir, kSettingsFile);
    // Keep writing to the user copy once it has taken precedence over the portable settings.
    return existing == join_path(dir, kSettingsFile) ? player_files(dir).settings() : existing;
}

ui::MenuSettings to_menu(const Settings& s) {
    ui::MenuSettings m;
    m.brightness = s.brightness;
    m.menu_auto_close = s.menu_auto_close;
    m.energy_always = s.energy_always;
    m.auto_change_weapons = s.auto_change_weapons;
    m.dialogue = int(s.dialogue);
    m.left_hand_mouse = s.left_hand_mouse;
    m.modern_controls = s.controls == Settings::ControlScheme::Modern;
    m.keys.assign(std::begin(s.keys.vk), std::end(s.keys.vk));
    m.sfx_volume = s.sfx_volume, m.music_volume = s.music_volume, m.speech_volume = s.speech_volume;
    return m;
}

void from_menu(Settings& s, const ui::MenuSettings& m) {
    s.brightness = std::max(0, std::min(100, m.brightness));
    s.menu_auto_close = m.menu_auto_close;
    s.energy_always = m.energy_always;
    s.auto_change_weapons = m.auto_change_weapons;
    s.dialogue = Settings::Dialogue(((m.dialogue % 3) + 3) % 3);
    s.left_hand_mouse = m.left_hand_mouse;
    s.controls = m.modern_controls ? Settings::ControlScheme::Modern : Settings::ControlScheme::Classic;
    if (m.keys.size() == size_t(kKeyActionCount)) std::copy(m.keys.begin(), m.keys.end(), s.keys.vk);
    s.sfx_volume = std::max(0, std::min(100, m.sfx_volume));
    s.music_volume = std::max(0, std::min(100, m.music_volume));
    s.speech_volume = std::max(0, std::min(100, m.speech_volume));
}

ui::KeyRows menu_key_rows(ui::Lang lang) {
    ui::KeyRows r;
    const KeyBindings defaults;
    for (int i = 0; i < kKeyActionCount; ++i) {
        r.labels.push_back(action_label(KeyAction(i), lang));
        r.defaults.push_back(defaults.vk[i]);
    }
    r.name = [lang](int vk) { return ui::latin(lang, binding_key_name(vk)); };
    r.bindable = [](int vk) { return bindable_key(vk); };
    return r;
}

float volume_gain(int percent) {
    const float v = float(std::max(0, std::min(100, percent))) / 100.0f;
    return v * v;
}

void apply_audio_settings(const Settings& s, AudioDevice& device) {
    device.set_category_volume(SoundCategory::Effects, volume_gain(s.sfx_volume));
    device.set_category_volume(SoundCategory::Speech, volume_gain(s.speech_volume));
    device.set_category_volume(SoundCategory::Music, volume_gain(s.music_volume));
}

void apply_showcase_audio(AudioDevice& device, bool music) {
    Settings s;
    if (!music) s.music_volume = 0;
    apply_audio_settings(s, device);
}

void brightness_table(int brightness, unsigned char out[256]) {
    const int b = std::max(0, std::min(100, brightness));
    const double gamma = std::pow(2.0, double(50 - b) / 50.0);  // 0 -> 2 (dunkler), 100 -> 0,5 (heller)
    for (int i = 0; i < 256; ++i) out[i] = (unsigned char)std::lround(255.0 * std::pow(double(i) / 255.0, gamma));
}

}  // namespace silver::game
