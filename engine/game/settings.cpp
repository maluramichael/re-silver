#include "game/settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <sstream>

#include "audio/audio_device.h"
#include "core/file.h"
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
            return "sprache";
        case Settings::Dialogue::Both:
            return "beides";
    }
    return "beides";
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
            return "glatt";
        case Settings::Filter::Edge:
            return "kanten";
    }
    return "pixel";
}

// "taste_<aktion>=<name>": setzt die Belegung; false, wenn der Schlüssel keine Aktion benennt. "keine" löst die Taste.
bool parse_key_binding(KeyBindings& keys, const std::string& key, const std::string& val, bool& ok) {
    for (int i = 0; i < kKeyActionCount; ++i) {
        if (key != action_ini_name(KeyAction(i))) continue;
        const int vk = lower(val) == "keine" ? 0 : binding_key_code(val);
        ok = vk != 0 || lower(val) == "keine";
        if (ok) keys.vk[i] = vk;
        return true;
    }
    return false;
}

}  // namespace

bool Settings::operator==(const Settings& o) const {
    return brightness == o.brightness && menu_auto_close == o.menu_auto_close && energy_always == o.energy_always &&
           auto_change_weapons == o.auto_change_weapons && dialogue == o.dialogue &&
           left_hand_mouse == o.left_hand_mouse && sfx_volume == o.sfx_volume && music_volume == o.music_volume &&
           speech_volume == o.speech_volume && skip_intro == o.skip_intro && save_anywhere == o.save_anywhere &&
           controls == o.controls && menu_key == o.menu_key && keys == o.keys && developer_tabs == o.developer_tabs &&
           original_mode == o.original_mode && window_scale == o.window_scale && fullscreen == o.fullscreen &&
           fullscreen_exclusive == o.fullscreen_exclusive && integer_scaling == o.integer_scaling &&
           blur_borders == o.blur_borders && output_width == o.output_width && output_height == o.output_height &&
           aspect == o.aspect && filter == o.filter && sharp == o.sharp && direct3d == o.direct3d;
}

Settings parse_settings(const std::string& text, std::vector<std::string>* warnings) {
    Settings s;
    auto warn = [&](const std::string& w) {
        if (warnings) warnings->push_back(w);
    };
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
        const std::string key = lower(trim(line.substr(0, eq)));
        const std::string val = trim(line.substr(eq + 1));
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
        if (key == "helligkeit")
            set_int(s.brightness, 0, 100);
        else if (key == "menue_auto_schliessen")
            set_bool(s.menu_auto_close);
        else if (key == "energieanzeige_immer")
            set_bool(s.energy_always);
        else if (key == "waffenwechsel_automatisch")
            set_bool(s.auto_change_weapons);
        else if (key == "dialog") {
            const std::string l = lower(val);
            if (l == "text")
                s.dialogue = Settings::Dialogue::Text;
            else if (l == "sprache")
                s.dialogue = Settings::Dialogue::Speech;
            else if (l == "beides")
                s.dialogue = Settings::Dialogue::Both;
            else
                ok = false;
        } else if (key == "linkshaender_maus")
            set_bool(s.left_hand_mouse);
        else if (key == "lautstaerke_effekte")
            set_int(s.sfx_volume, 0, 100);
        else if (key == "lautstaerke_musik")
            set_int(s.music_volume, 0, 100);
        else if (key == "lautstaerke_sprache")
            set_int(s.speech_volume, 0, 100);
        else if (key == "intro") {
        }  // alter Schlüssel (play_intro, umgekehrt): ignoriert, gilt skipintro
        else if (key == "skipintro")
            set_bool(s.skip_intro);
        else if (key == "originalmodus")
            set_bool(s.original_mode);
        else if (key == "speichern_ueberall")
            set_bool(s.save_anywhere);
        else if (key == "steuerung") {
            const std::string l = lower(val);
            if (l == "klassisch")
                s.controls = Settings::ControlScheme::Classic;
            else if (l == "modern")
                s.controls = Settings::ControlScheme::Modern;
            else
                ok = false;
        } else if (key == "menuetaste") {
            const int vk = key_code(val);
            ok = vk >= 0;
            if (ok) s.menu_key = vk;
        } else if (key == "entwicklerreiter")
            set_bool(s.developer_tabs);
        else if (key == "fenster_faktor")
            set_int(s.window_scale, 0, 8);
        else if (key == "vollbild")
            set_bool(s.fullscreen);
        else if (key == "vollbild_exklusiv")
            set_bool(s.fullscreen_exclusive);
        else if (key == "skalierung") {
            const std::string l = lower(val);
            if (l == "ganzzahlig")
                s.integer_scaling = true;
            else if (l == "einpassen")
                s.integer_scaling = false;
            else
                ok = false;
        } else if (key == "raender") {
            const std::string l = lower(val);
            if (l == "unscharf")
                s.blur_borders = true;
            else if (l == "schwarz")
                s.blur_borders = false;
            else
                ok = false;
        } else if (key == "aufloesung") {
            int w = 0, h = 0;
            const size_t x = val.find('x');
            if (x != std::string::npos && parse_int(trim(val.substr(0, x)), w) &&
                parse_int(trim(val.substr(x + 1)), h) && w >= 320 && h >= 240 && w <= 7680 && h <= 4320)
                s.output_width = w, s.output_height = h;
            else
                ok = false;
        } else if (key == "seitenverhaeltnis") {
            if (val == "4:3")
                s.aspect = Settings::Aspect::Classic4x3;
            else if (val == "16:9")
                s.aspect = Settings::Aspect::Wide16x9;
            else if (val == "16:10")
                s.aspect = Settings::Aspect::Wide16x10;
            else
                ok = false;
        } else if (key == "scharf") {
            const std::string l = lower(val);
            if (l == "aus")
                s.sharp = 1;
            else if (l == "auto")
                s.sharp = 0;
            else if (l == "2" || l == "3" || l == "4")
                s.sharp = l[0] - '0';
            else
                ok = false;
        } else if (key == "ausgabe") {
            const std::string l = lower(val);
            if (l == "gdi")
                s.direct3d = false;
            else if (l == "d3d9")
                s.direct3d = true;
            else
                ok = false;
        } else if (key == "filter") {
            const std::string l = lower(val);
            if (l == "pixel")
                s.filter = Settings::Filter::Pixel;
            else if (l == "glatt")
                s.filter = Settings::Filter::Smooth;
            else if (l == "kanten")
                s.filter = Settings::Filter::Edge;
            else
                ok = false;
        } else if (parse_key_binding(s.keys, key, val, ok)) {
            // Tastenbelegung, Wert geprüft
        } else {
            warn("Zeile " + std::to_string(line_no) + ": unbekannter Schlüssel " + key);
            continue;
        }
        if (!ok) {
            std::string msg = "Zeile " + std::to_string(line_no) + ": Wert '";
            msg += val;
            msg += "' für ";
            msg += key;
            msg += " nicht lesbar";
            warn(msg);
        }
    }
    return s;
}

bool skip_startup_movies(const Settings& s, bool force_skip, bool force_play) {
    return force_play ? false : force_skip || s.intro_skipped();
}

std::string format_settings(const Settings& s) {
    std::ostringstream o;
    auto yn = [](bool v) { return v ? "ja" : "nein"; };
    o << "; silver.ini: Einstellungen von re-silver (docs/module-ablauf.md). Wird bei jeder Änderung neu "
         "geschrieben.\r\n";
    o << "[optionen]\r\n";
    o << "helligkeit=" << s.brightness << "\r\n";
    o << "menue_auto_schliessen=" << yn(s.menu_auto_close) << "\r\n";
    o << "energieanzeige_immer=" << yn(s.energy_always) << "\r\n";
    o << "waffenwechsel_automatisch=" << yn(s.auto_change_weapons) << "\r\n";
    o << "dialog=" << dialogue_name(s.dialogue) << "\r\n";
    o << "linkshaender_maus=" << yn(s.left_hand_mouse) << "\r\n";
    o << "[ton]\r\n";
    o << "lautstaerke_effekte=" << s.sfx_volume << "\r\n";
    o << "lautstaerke_musik=" << s.music_volume << "\r\n";
    o << "lautstaerke_sprache=" << s.speech_volume << "\r\n";
    o << "[ablauf]\r\n";
    o << "skipintro=" << yn(s.skip_intro) << "\r\n";
    o << "originalmodus=" << yn(s.original_mode) << "\r\n";
    o << "speichern_ueberall=" << yn(s.save_anywhere) << "\r\n";
    o << "; entwicklerreiter=ja: Reiter für Entwickler im internen Menü (nie im Original-Modus)\r\n";
    o << "entwicklerreiter=" << yn(s.developer_tabs) << "\r\n";
    o << "[steuerung]\r\n";
    o << "steuerung=" << (s.controls == Settings::ControlScheme::Modern ? "modern" : "klassisch") << "\r\n";
    o << "; menuetaste: Taste des internen Menüs (F4, F9 bis F12, Insert, Home, End, Pause)\r\n";
    o << "menuetaste=" << key_name(s.menu_key) << "\r\n";
    o << "; taste_*: Belegung der Tasten (Optionen > Tastatur konfigurieren), Name wie A, 5, F6, Space, Tab, Up; keine "
         "= frei\r\n";
    for (int i = 0; i < kKeyActionCount; ++i) {
        const std::string name = binding_key_name(s.keys.vk[i]);
        o << action_ini_name(KeyAction(i)) << "=" << (name.empty() ? "keine" : name) << "\r\n";
    }
    o << "[anzeige]\r\n";
    o << "; fenster_faktor=0: größter Faktor, der auf den Bildschirm passt. Alt+Enter schaltet das Vollbild um.\r\n";
    o << "fenster_faktor=" << s.window_scale << "\r\n";
    o << "vollbild=" << yn(s.fullscreen) << "\r\n";
    o << "; vollbild_exklusiv=ja: Bildschirmmodus 640x480 mal ganzer Faktor statt randlos in Desktopgröße\r\n";
    o << "vollbild_exklusiv=" << yn(s.fullscreen_exclusive) << "\r\n";
    o << "; skalierung=ganzzahlig|einpassen, raender=unscharf|schwarz\r\n";
    o << "skalierung=" << (s.integer_scaling ? "ganzzahlig" : "einpassen") << "\r\n";
    o << "raender=" << (s.blur_borders ? "unscharf" : "schwarz") << "\r\n";
    o << "aufloesung=" << s.output_width << "x" << s.output_height << "\r\n";
    o << "seitenverhaeltnis=" << aspect_name(s.aspect) << "\r\n";
    o << "; scharf=aus|2|3|4: Figuren in 2- bis 4-facher Auflösung rastern statt vergrößern (nie im "
         "Original-Modus)\r\n";
    o << "scharf="
      << (s.sharp == 0  ? std::string("auto")
          : s.sharp > 1 ? std::to_string(s.sharp)
                        : std::string("aus"))
      << "\r\n";
    o << "; ausgabe=gdi|d3d9: Direct3D 9 skaliert auf der Grafikkarte (ohne Gerät bleibt es bei GDI); "
         "filter=pixel|glatt\r\n";
    o << "ausgabe=" << (s.direct3d ? "d3d9" : "gdi") << "\r\n";
    o << "filter=" << filter_name(s.filter) << "\r\n";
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
    return path_join(exe_directory(), "silver.ini");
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

ui::KeyRows menu_key_rows() {
    ui::KeyRows r;
    const KeyBindings defaults;
    for (int i = 0; i < kKeyActionCount; ++i) {
        r.labels.push_back(action_label(KeyAction(i)));
        r.defaults.push_back(defaults.vk[i]);
    }
    r.name = [](int vk) { return binding_key_name(vk); };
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

void brightness_table(int brightness, unsigned char out[256]) {
    const int b = std::max(0, std::min(100, brightness));
    const double gamma = std::pow(2.0, double(50 - b) / 50.0);  // 0 -> 2 (dunkler), 100 -> 0,5 (heller)
    for (int i = 0; i < 256; ++i) out[i] = (unsigned char)std::lround(255.0 * std::pow(double(i) / 255.0, gamma));
}

}  // namespace silver::game
