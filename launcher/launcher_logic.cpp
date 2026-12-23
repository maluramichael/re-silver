#include "launcher_logic.h"

#include <windows.h>
#include <shellapi.h>

#include <sstream>

#include "game_check.h"

namespace silver::launcher {

const DevSwitch kDevSwitches[] = {
    // Reiter Playthrough (Autopilot, Zusehen) und Developer (Ablauf, Aufnahmen)
    {L"-combat-bot", L"combat_bot", DevSwitch::Flag, DevSwitch::Playthrough, L"Combat autopilot for David", false,
     true},
    {L"-autopilot", L"autopilot", DevSwitch::Flag, DevSwitch::Playthrough, L"Click through dialogues", false, true},
    {L"-autopilot-seed", L"autopilot_seed", DevSwitch::Value, DevSwitch::Playthrough, L"Random seed", false, true},
    {L"-autopilot-from", L"autopilot_from", DevSwitch::Value, DevSwitch::Playthrough, L"Run from section", false, true},
    {L"-autopilot-to", L"autopilot_to", DevSwitch::Value, DevSwitch::Playthrough, L"Run to section", false, true},
    {L"-autopilot-saves", L"autopilot_saves", DevSwitch::Value, DevSwitch::Playthrough, L"Section saves folder", false,
     true},
    {L"-mute", L"mute", DevSwitch::Flag, DevSwitch::Developer, L"No sound", false},
    {L"-input", L"input", DevSwitch::Value, DevSwitch::Developer, L"Input script or @file", true, true},
    {L"-shot", L"shot", DevSwitch::Value, DevSwitch::Developer, L"Screenshot .bmp", true, true},
    {L"-shot-at", L"shot_at", DevSwitch::Value, DevSwitch::Developer, L"at second", false, true},
    {L"-quit", L"quit", DevSwitch::Value, DevSwitch::Developer, L"Quit after s", false, true},
    {L"-shot-tick", L"shot_tick", DevSwitch::Value, DevSwitch::Developer, L"Shot at tick", false, true},
    {L"-quit-tick", L"quit_tick", DevSwitch::Value, DevSwitch::Developer, L"Quit at tick", false, true},
    {L"-speed", L"speed", DevSwitch::Value, DevSwitch::Developer, L"Speed factor", false, true},
    {L"-scale", L"scale", DevSwitch::Value, DevSwitch::Developer, L"Window factor", false},
    {L"-controls", L"controls", DevSwitch::Value, DevSwitch::Developer, L"classic/modern", false},
    {L"-sharp", L"sharp", DevSwitch::Value, DevSwitch::Developer, L"Sharp figures 2 to 4", false},
    {L"-output", L"output", DevSwitch::Value, DevSwitch::Developer, L"gdi/d3d9", false},
    {L"-res", L"res", DevSwitch::Value, DevSwitch::Developer, L"Resolution WxH", false},
    {L"-snapshot-tick", L"snapshot_tick", DevSwitch::Value, DevSwitch::Developer, L"at tick", false, true},
    {L"-load", L"load", DevSwitch::Value, DevSwitch::Developer, L"Load snapshot", true, true},
    {L"-snapshot", L"snapshot", DevSwitch::Value, DevSwitch::Developer, L"Write snapshot", true, true},
    {L"-snapshot-dir", L"snapshot_dir", DevSwitch::Value, DevSwitch::Developer, L"Per room", true, true},
    {L"-saves", L"saves", DevSwitch::Value, DevSwitch::Developer, L"Savegame folder", true},
    {L"-ini", L"ini", DevSwitch::Value, DevSwitch::Developer, L"Settings file", true},
    // Reiter Playthrough: der Durchspiel-Lauf zum Zusehen (app/showcase.h)
    {L"-showcase", L"showcase", DevSwitch::Flag, DevSwitch::Playthrough, L"Watch the playthrough", false, true},
    {L"-showcase-sound", L"showcase_sound", DevSwitch::Flag, DevSwitch::Playthrough, L"with sound", false, true},
    {L"-showcase-hold", L"showcase_hold", DevSwitch::Flag, DevSwitch::Playthrough, L"keep open", false, true},
    {L"-showcase-window", L"showcase_window", DevSwitch::Value, DevSwitch::Playthrough, L"Tile", false, true},
    {L"-showcase-speed", L"showcase_speed", DevSwitch::Value, DevSwitch::Playthrough, L"Speed", false, true},
    {L"-showcase-record", L"showcase_record", DevSwitch::Value, DevSwitch::Playthrough, L"Record MP4", false, true},
    {L"-showcase-tempo", L"showcase_tempo", DevSwitch::Value, DevSwitch::Playthrough, L"Video speed", false, true},
    // Reiter Start state: womit ein Spiel beginnt
    {L"-arrive", L"arrive", DevSwitch::Value, DevSwitch::Start, L"Arrive by exit", false},
    {L"-state", L"state", DevSwitch::Value, DevSwitch::Start, L"Room state", false},
    {L"-hero", L"hero", DevSwitch::List, DevSwitch::Start, L"Companions", true},
    {L"-enemy", L"enemy", DevSwitch::List, DevSwitch::Start, L"Enemies name:x,z", true},
    {L"-item", L"item", DevSwitch::List, DevSwitch::Start, L"Give items", false},
    {L"-equip", L"equip", DevSwitch::List, DevSwitch::Start, L"Equip items", false},
    {L"-gold", L"gold", DevSwitch::Value, DevSwitch::Start, L"Gold", false},
    {L"-drop", L"drop", DevSwitch::List, DevSwitch::Start, L"Drop items", false},
    {L"-orbs", L"orbs", DevSwitch::Value, DevSwitch::Start, L"Orbs: all or 0,1", false},
    {L"-orb-level", L"orb_level", DevSwitch::Value, DevSwitch::Start, L"Orb level", false},
    {L"-magic-modern", L"magic_modern", DevSwitch::Flag, DevSwitch::Start, L"Modern magic keys", false},
};
const size_t kDevSwitchCount = sizeof(kDevSwitches) / sizeof(kDevSwitches[0]);

namespace {

// Schalter, deren Bedienelement nicht in der Tabelle steht, und Ausnahmen mit Grund.
struct Covered {
    const char* name;
    const char* how;
};
const Covered kOtherSwitches[] = {
    // Kein Bedienelement: Play startete ein Spiel ohne Fenster, der Launcher schließt sich, und nur der Task-Manager
    // beendet es (SIL-6035). Nur auf der Kommandozeile, siehe kHiddenRun.
    {"-background", "Ausnahme: Spiel ohne Fenster"},
    {"-headless", "Ausnahme: Spiel ohne Fenster"},
    {"-data", "Reiter Game: Silver folder"},
    {"-shell", "setzt der Launcher selbst, wenn kein Startraum und kein direktes Spiel gewählt ist"},
    {"-game", "Reiter Start state: Start room, Start in the game"},
    {"-skipintro", "Reiter Game: Skip the intro movies (silver.ini)"},
    {"-playintro", "Reiter Game: Haken aus (silver.ini)"},
    {"-no-intro", "alter Name von -skipintro"},
    // Betrachter zum Prüfen einzelner Dateien (app/main.cpp, ui_views, gamedata_view): kein Spielstart.
    {"-room", "Betrachter"},
    {"-raw", "Betrachter"},
    {"-sprite", "Betrachter"},
    {"-model", "Betrachter"},
    {"-anim", "Betrachter"},
    {"-model-yaw", "Betrachter"},
    {"-overlay", "Betrachter"},
    {"-sound", "Betrachter"},
    {"-music", "Betrachter"},
    {"-video", "Betrachter"},
    {"-video-dir", "Betrachter"},
    {"-video-start", "Betrachter"},
    {"-loop", "Betrachter"},
    {"-no-room", "Betrachter"},
    {"-actor", "Betrachter"},
    {"-nav", "Betrachter"},
    {"-nav-path", "Betrachter"},
    {"-nav-exit", "Betrachter"},
    {"-scroll", "Betrachter"},
    {"-script-trace", "Betrachter"},
    {"-menu", "Betrachter"},
    {"-ui-demo", "Betrachter"},
    {"-map", "Betrachter"},
    {"-dialog", "Betrachter"},
    {"-font", "Betrachter"},
    {"-menu-page", "Betrachter"},
    {"-ui-page", "Betrachter"},
    {"-ui-steps", "Betrachter"},
    {"-mouse", "Betrachter"},
    {"-gamedata", "Betrachter"},
    {"-gamedata-anim-s", "Betrachter"},
    {"-gamedata-sheet", "Betrachter"},
    {"-gamedata-page", "Betrachter"},
};

// ini-Schlüssel und das Feld von Settings, das launcher.cpp dafür schreibt; nullptr: Ausnahme.
const Covered kIniKeys[] = {
    {"brightness", "brightness"},
    {"menu_auto_close", "menu_auto_close"},
    {"energy_bar_always", "energy_always"},
    {"auto_weapon_change", "auto_change_weapons"},
    {"dialogue", "dialogue"},
    {"left_handed_mouse", "left_hand_mouse"},
    {"sfx_volume", "sfx_volume"},
    {"music_volume", "music_volume"},
    {"speech_volume", "speech_volume"},
    {"skip_intro", "skip_intro"},
    {"original_mode", "original_mode"},
    {"save_anywhere", "save_anywhere"},
    {"unlimited_party", "unlimited_party"},
    {"controls", "controls"},
    {"menu_key", "menu_key"},
    {"developer_tabs", "developer_tabs"},
    {"window_scale", "window_scale"},
    {"window", "fullscreen"},
    {"fullscreen", "fullscreen"},
    {"fullscreen_exclusive", "fullscreen_exclusive"},
    {"integer_scale", "integer_scaling"},
    {"borders", "blur_borders"},
    {"intro", nullptr},  // alter Schlüssel, wird ignoriert
    {"width", "output_width"},
    {"height", "output_height"},
    {"aufloesung", nullptr},  // bis 0.12.2, ohne Wirkung
    {"aspect", "aspect"},
    {"sharp", "sharp"},
    {"renderer", "direct3d"},
    {"filter", "filter"},
};

// Regeln von CommandLineToArgvW und der CRT: Backslashes vor einem Anführungszeichen (auch dem schließenden) zählen
// doppelt, das Anführungszeichen selbst bekommt noch einen.
std::wstring quoted(const std::wstring& s) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : s) {
        if (c == L'"') out.append(slashes + 1, L'\\');
        slashes = c == L'\\' ? slashes + 1 : 0;
        out += c;
    }
    out.append(slashes, L'\\');
    return out + L"\"";
}

std::wstring value(const std::wstring& v) {
    for (wchar_t c : v) {
        const bool plain = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') ||
                           std::wstring(L"._,:/-").find(c) != std::wstring::npos;
        if (!plain) return quoted(v);
    }
    return v;
}

// Zeichenketten hinter `prefix` bis zum nächsten Anführungszeichen, wenn sie aus a-z, 0-9, '_' und '-' bestehen.
std::vector<std::string> quoted_after(const std::string& source, const std::string& prefix) {
    std::vector<std::string> out;
    for (size_t at = source.find(prefix); at != std::string::npos; at = source.find(prefix, at + 1)) {
        const size_t from = at + prefix.size();
        size_t end = from;
        while (end < source.size() && ((source[end] >= 'a' && source[end] <= 'z') || source[end] == '-' ||
                                       source[end] == '_' || (source[end] >= '0' && source[end] <= '9')))
            ++end;
        if (end > from && end < source.size() && source[end] == '"') out.push_back(source.substr(from, end - from));
    }
    return out;
}

// Verstecken das Spiel: nie auf der Kommandozeile des Launchers, auch nicht aus "More switches", nie in launcher.ini.
struct HiddenRun {
    const wchar_t* sw;
    const wchar_t* key;  // Schlüssel, den Fassungen bis 0.14.0 schreiben konnten
};
const HiddenRun kHiddenRun[] = {{L"-background", L"background"}, {L"-headless", L"headless"}};

enum class Drop { Nothing, Word, WordAndValue };

// Die Argumentzeile ohne die Schalter, die `rule` verwirft; unverändert, wenn keiner darin steht.
std::wstring without(const std::wstring& args, Drop (*rule)(const std::wstring& word)) {
    if (args.empty()) return args;
    int n = 0;
    LPWSTR* v = CommandLineToArgvW((L"x " + args).c_str(), &n);  // das erste Wort zählt als Programmname
    if (!v) return args;
    std::wstring out;
    bool dropped = false;
    for (int i = 1; i < n; ++i) {
        const std::wstring word = v[i];
        const Drop drop = rule(word);
        if (drop != Drop::Nothing) {
            dropped = true;
            if (drop == Drop::WordAndValue) ++i;
            continue;
        }
        if (!out.empty()) out += L' ';
        out += word.empty() ? quoted(word) : value(word);
    }
    LocalFree(static_cast<HLOCAL>(v));
    return dropped ? out : args;
}

Drop drop_hidden(const std::wstring& word) {
    for (const HiddenRun& h : kHiddenRun)
        if (word == h.sw) return Drop::Word;
    return Drop::Nothing;
}

Drop drop_once(const std::wstring& word) {
    for (size_t k = 0; k < kDevSwitchCount; ++k)
        if (kDevSwitches[k].once && word == kDevSwitches[k].sw)
            return kDevSwitches[k].kind == DevSwitch::Flag ? Drop::Word : Drop::WordAndValue;
    return drop_hidden(word);
}

std::string narrow(const wchar_t* w) {
    std::string r;
    for (; *w; ++w) r += char(*w);
    return r;
}

}  // namespace

bool valid_room(const std::wstring& room) {
    int slashes = 0;
    if (room.empty()) return false;
    for (wchar_t c : room) {
        if (c == L'/') {
            ++slashes;
            continue;
        }
        const bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_';
        if (!ok) return false;
    }
    return slashes == 1 && room.front() != L'/' && room.back() != L'/';
}

std::wstring build_command_line(const Prefs& p) {
    std::wstring a;
    const bool room = valid_room(p.room);
    // Zusehen spielt seine eigene Route: nur Spielordner, -mute, der Startwert des Zufalls und die Schalter des
    // Schaufensters gehen mit, sonst lehnte es gemerkte Schalter oder den Startzustand ab.
    const auto watch = p.dev.find(L"-showcase");
    const bool show = watch != p.dev.end() && watch->second == L"1";
    a += show ? L"-showcase" : room ? L"-game " + p.room : p.new_game ? L"-game" : L"-shell";
    if (!p.game_dir.empty()) a += L" -data " + quoted(p.game_dir);
    if (!show && !room && !p.new_game) {
        if (p.play_intro)
            a += L" -playintro";
        else if (p.skip_intro)
            a += L" -skipintro";
    }
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const DevSwitch& s = kDevSwitches[i];
        const auto it = p.dev.find(s.sw);
        if (it == p.dev.end() || it->second.empty()) continue;
        const std::wstring name = s.sw;
        // Was run_showcase annimmt; -shot-at gehört nicht dazu.
        if (show && name != L"-mute" && name != L"-shot" && name != L"-shot-tick" && name != L"-quit" &&
            name != L"-quit-tick" && name.compare(0, 11, L"-autopilot-") != 0 &&
            name.compare(0, 10, L"-showcase-") != 0)
            continue;
        if (s.kind == DevSwitch::Flag) {
            if (it->second == L"1") a += std::wstring(L" ") + s.sw;
        } else if (s.kind == DevSwitch::List) {
            std::wstringstream ss(it->second);
            for (std::wstring part; ss >> part;) a += std::wstring(L" ") + s.sw + L" " + value(part);
        } else {
            a += std::wstring(L" ") + s.sw + L" " + value(it->second);
        }
    }
    const std::wstring extra = show ? std::wstring() : without(p.extra, drop_hidden);
    if (!extra.empty()) a += L" " + extra;
    return a;
}

std::wstring without_once_switches(const std::wstring& args) {
    return without(args, drop_once);
}

void read_ini(const std::wstring& path, Prefs& p) {
    setup::make_unicode_ini(path, setup::IniUse::Read);
    auto str = [&](const wchar_t* key) {
        wchar_t buf[1024] = {};
        GetPrivateProfileStringW(L"launcher", key, L"", buf, 1024, path.c_str());
        return std::wstring(buf);
    };
    p.game_dir = str(L"game");
    p.room = str(L"room");
    p.new_game = str(L"new_game") == L"1";
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const DevSwitch& s = kDevSwitches[i];
        const std::wstring v = s.once ? std::wstring() : str(s.key);
        p.dev[s.sw] = s.kind == DevSwitch::Flag && v != L"1" ? std::wstring() : v;
    }
    p.extra = without_once_switches(str(L"extra"));
}

bool write_ini(const std::wstring& path, const Prefs& p) {
    bool ok = true;
    setup::make_unicode_ini(path, setup::IniUse::Write);
    auto put = [&](const wchar_t* key, const wchar_t* v) {  // v == nullptr löscht den Schlüssel
        if (!WritePrivateProfileStringW(L"launcher", key, v, path.c_str())) ok = false;
    };
    put(L"game", p.game_dir.c_str());
    put(L"room", p.room.c_str());
    put(L"new_game", p.new_game ? L"1" : L"0");
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const DevSwitch& s = kDevSwitches[i];
        const auto it = p.dev.find(s.sw);
        put(s.key, s.once ? nullptr : it == p.dev.end() ? L"" : it->second.c_str());
    }
    for (const HiddenRun& h : kHiddenRun) put(h.key, nullptr);
    put(L"extra", without_once_switches(p.extra).c_str());
    return ok;
}

std::vector<std::string> parser_switches(const std::string& source) {
    std::vector<std::string> out;
    for (const std::string& s : quoted_after(source, "== \"-")) out.push_back("-" + s);
    return out;
}

bool switch_covered(const std::string& name) {
    for (size_t i = 0; i < kDevSwitchCount; ++i)
        if (narrow(kDevSwitches[i].sw) == name) return true;
    for (const Covered& c : kOtherSwitches)
        if (name == c.name) return true;
    return false;
}

std::vector<std::string> ini_keys(const std::string& settings_source) {
    return quoted_after(settings_source, "key == \"");
}

bool ini_key_covered(const std::string& key, const std::string& launcher_source) {
    for (const Covered& c : kIniKeys)
        if (key == c.name)
            return !c.how || launcher_source.find(std::string("s.") + c.how + " = ") != std::string::npos;
    return false;
}

}  // namespace silver::launcher
