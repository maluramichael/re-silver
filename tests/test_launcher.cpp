// Launcher (launcher/launcher_logic.*, docs/launcher.md) ohne Fenster: Kommandozeile aus den Feldern, und der
// Abgleich mit den Quellen: jeder Startschalter der Engine und jeder ini-Schlüssel hat ein Bedienelement oder eine
// begründete Ausnahme (re-playbook Abschnitt 11).
#include <windows.h>
#include <shellapi.h>

#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "launcher_logic.h"
#include "platform/start_mode.h"

using namespace silver;
using namespace silver::launcher;
using silver::test::check;

namespace {

std::string source(const std::string& rel) {
    const std::vector<uint8_t> bytes = read_file(std::string(SILVER_SOURCE_DIR) + "/" + rel);
    return std::string(bytes.begin(), bytes.end());
}

std::vector<std::string> app_sources() {
    std::vector<std::string> out;
    WIN32_FIND_DATAA f;
    const HANDLE h = FindFirstFileA((std::string(SILVER_SOURCE_DIR) + "/app/*.cpp").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return out;
    do out.push_back(source(std::string("app/") + f.cFileName));
    while (FindNextFileA(h, &f));
    FindClose(h);
    return out;
}

std::vector<std::wstring> split(const std::wstring& args) {
    int n = 0;
    LPWSTR* v = CommandLineToArgvW((L"x.exe " + args).c_str(), &n);
    std::vector<std::wstring> out(v + 1, v + n);
    LocalFree(static_cast<HLOCAL>(v));
    return out;
}

std::string ascii(const std::wstring& w) {
    std::string out;
    for (const wchar_t c : w) out += char(c);
    return out;
}

}  // namespace

SILVER_TEST(launcher_command_line) {
    Prefs p;
    check(build_command_line(p) == L"-shell", "ohne alles: Spielablauf");
    p.game_dir = L"C:\\GOG Games\\Silver";
    check(build_command_line(p) == L"-shell -data \"C:\\GOG Games\\Silver\"", "Spielordner in Anführungszeichen");
    p.game_dir = L"D:\\Spiele\\Silver\\";
    check(build_command_line(p) == L"-shell -data \"D:\\Spiele\\Silver\\\\\"" &&
              split(build_command_line(p))[2] == p.game_dir,
          "Backslash am Ende verdoppelt, kommt unverändert an");
    p.game_dir = L"C:\\g";
    p.skip_intro = true;
    p.dev[L"-mute"] = L"1";
    p.dev[L"-combat-bot"] = L"1";
    check(build_command_line(p) == L"-shell -data \"C:\\g\" -skipintro -combat-bot -mute", "Schalter des Spielablaufs");
    p.play_intro = true;
    check(build_command_line(p).find(L"-playintro") != std::wstring::npos &&
              build_command_line(p).find(L"-skipintro") == std::wstring::npos,
          "-playintro schlägt -skipintro");
    p.room = L"gno/boilarea";
    p.dev[L"-combat-bot"] = L"";
    p.dev[L"-shot"] = L"C:\\bild.bmp";
    p.dev[L"-shot-at"] = L"2.5";
    p.dev[L"-quit"] = L"4";
    p.dev[L"-hero"] = L" hbeth  hjug ";
    p.extra = L"-scale 2";
    check(build_command_line(p) ==
              L"-game gno/boilarea -data \"C:\\g\" -mute -shot \"C:\\bild.bmp\" "
              L"-shot-at 2.5 -quit 4 -hero hbeth -hero hjug -scale 2",
          "Startraum: -game, Aufnahme, Zeitlimit, Listen je Wert, weitere Schalter");
    Prefs watch =
        p;  // alles gesetzt: Zusehen nimmt nur Spielordner, -mute, Bild und Ende, den Startwert und eigene Schalter mit
    watch.dev[L"-showcase"] = L"1";
    watch.dev[L"-showcase-speed"] = L"4";
    watch.dev[L"-autopilot-seed"] = L"3";
    watch.dev[L"-autopilot-from"] = L"06_keller";
    check(build_command_line(watch) ==
              L"-showcase -data \"C:\\g\" -autopilot-seed 3 -autopilot-from 06_keller -mute -shot \"C:\\bild.bmp\" "
              L"-quit 4 -showcase-speed 4",
          "Zusehen ohne Startzustand, Aufnahme und weitere Schalter");
    Prefs now;
    now.new_game = true;
    check(build_command_line(now) == L"-game", "direkt ins Spiel ohne Raum");
    check(valid_room(L"gno/boilarea") && valid_room(L"rain/cld_rd_3") && !valid_room(L"gno") && !valid_room(L"a/b/c") &&
              !valid_room(L"gno/boil area") && !valid_room(L"gno/x -quit") && !valid_room(L"/x") && !valid_room(L""),
          "Raumname: gebiet/raum, nichts einschleusbar");
    Prefs bad;
    bad.room = L"gno/x -mute";
    check(build_command_line(bad) == L"-shell", "ungültiger Raum wird ignoriert");
}

// Alle Felder gefüllt, Windows zerlegt die Zeile: jeder Wert kommt unverändert an.
SILVER_TEST(launcher_arguments_survive) {
    const std::wstring awkward = L"wait,1;type, Anfang \"A\\\" B;shot,C:\\neuer ordner\\";
    Prefs p;
    for (size_t i = 0; i < kDevSwitchCount; ++i)
        p.dev[kDevSwitches[i].sw] = kDevSwitches[i].kind == DevSwitch::Flag ? L"1" : L"7";
    p.dev[L"-input"] = awkward;
    p.dev[L"-enemy"] = L"nimp:1,2 fsgrunt:-3,4";
    p.dev[L"-showcase"] = L"";  // ließe die übrigen Schalter weg (launcher_command_line)
    const std::vector<std::wstring> a = split(build_command_line(p));
    size_t found = 0;
    for (size_t i = 0; i < kDevSwitchCount; ++i)
        for (const std::wstring& x : a) found += x == kDevSwitches[i].sw ? 1 : 0;
    check(found == kDevSwitchCount, "jeder Schalter außer -showcase genau einmal, -enemy zweimal");
    bool input = false, enemy = false;
    for (size_t i = 0; i + 1 < a.size(); ++i) {
        input = input || (a[i] == L"-input" && a[i + 1] == awkward);
        enemy = enemy || (a[i] == L"-enemy" && a[i + 1] == L"fsgrunt:-3,4");
    }
    check(input && enemy, "Eingabefolge mit Leerzeichen, Anführungszeichen und Backslash kommt unverändert an");
}

SILVER_TEST(launcher_covers_engine) {
    std::set<std::string> found;
    for (const std::string& text : app_sources())
        for (const std::string& s : parser_switches(text)) found.insert(s);
    check(found.size() > 40 && found.count("-game") && found.count("-item") && found.count("-gamedata-page"),
          "Schalter aus app/*.cpp gelesen (" + std::to_string(found.size()) + ")");
    std::string missing;
    for (const std::string& s : found)
        if (!switch_covered(s)) missing += " " + s;
    check(missing.empty(), "jeder Schalter hat ein Feld im Launcher oder eine Ausnahme mit Grund:" + missing);
    std::string stale;
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        std::string name;
        for (const wchar_t* w = kDevSwitches[i].sw; *w; ++w) name += char(*w);
        if (!found.count(name)) stale += " " + name;
    }
    check(stale.empty(), "kein Feld für einen Schalter, den die Engine nicht kennt:" + stale);

    const std::vector<std::string> keys = ini_keys(source("engine/game/settings.cpp"));
    const std::string launcher = source("launcher/launcher.cpp");
    std::string unbound;
    for (const std::string& k : keys)
        if (!ini_key_covered(k, launcher)) unbound += " " + k;
    check(keys.size() >= 20 && unbound.empty(),
          "jeder der " + std::to_string(keys.size()) + " ini-Schlüssel hat ein Bedienelement:" + unbound);

    // Gegenprobe: ein neuer Schalter und ein neuer Schlüssel ohne Bedienelement fallen auf.
    const std::vector<std::string> fresh = parser_switches("else if (a == \"-neuer-schalter\") o.x = next();");
    check(fresh.size() == 1 && fresh[0] == "-neuer-schalter" && !switch_covered(fresh[0]),
          "Gegenprobe: unbekannter Schalter gilt als nicht abgedeckt");
    check(ini_keys("else if (key == \"neuer_wert\") set_int(s.x, 0, 1);") == std::vector<std::string>{"neuer_wert"} &&
              !ini_key_covered("neuer_wert", launcher) && !ini_key_covered("brightness", "kein Bedienelement"),
          "Gegenprobe: unbekannter Schlüssel und fehlendes Feld fallen auf");
}

// Kein Bedienelement startet ein Spiel ohne Fenster (SIL-6035): der Launcher schließt sich nach Play, und nur der
// Task-Manager könnte es beenden.
SILVER_TEST(launcher_never_hides_the_game) {
    auto hidden = [](const std::wstring& line) {
        std::vector<std::string> args;
        for (const std::wstring& w : split(line)) args.push_back(ascii(w));
        return hides_window(args, "0");  // "0" setzt Play (quiet::stay_visible)
    };
    std::string bad;
    Prefs all;
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const std::wstring sw = kDevSwitches[i].sw;
        const std::wstring v = kDevSwitches[i].kind == DevSwitch::Flag ? L"1" : L"7";
        Prefs one;
        one.dev[sw] = all.dev[sw] = v;
        if (hidden(build_command_line(one))) bad += " " + ascii(sw);
    }
    check(bad.empty(), "kein Haken und kein Feld versteckt das Spiel:" + bad);
    check(!hidden(build_command_line(all)), "alle zusammen auch nicht");
    all.dev[L"-showcase"] = L"";  // ließe "More switches" weg
    all.extra = L"-headless -scale 2 -background";
    const std::wstring line = build_command_line(all);
    check(!hidden(line) && line.find(L"-scale 2") != std::wstring::npos, "More switches: der Rest geht mit");
    check(hidden(L"-shell -background") && hidden(L"-shell -headless"), "Gegenprobe: beide Schalter fallen auf");
    check(switch_covered("-background") && switch_covered("-headless"), "beide stehen als Ausnahme mit Grund da");

    const std::string play = source("launcher/launcher.cpp");
    const size_t visible = play.find("quiet::stay_visible()"), start = play.find("CreateProcessW(");
    check(visible != std::string::npos && start != std::string::npos && visible < start,
          "Play verlangt ein Fenster, bevor es das Spiel startet");
}

// Einmal-Schalter (re-playbook Abschnitt 11): gelten für diesen Start, stehen nie in launcher.ini.
SILVER_TEST(launcher_one_shot_switches) {
    const std::set<std::wstring> expected = {
        L"-combat-bot",      L"-autopilot",       L"-autopilot-seed", L"-autopilot-from", L"-autopilot-to",
        L"-autopilot-saves", L"-input",           L"-shot",           L"-shot-at",        L"-quit",
        L"-shot-tick",       L"-quit-tick",       L"-speed",          L"-load",           L"-snapshot",
        L"-snapshot-tick",   L"-snapshot-dir",    L"-showcase",       L"-showcase-sound", L"-showcase-window",
        L"-showcase-speed",  L"-showcase-record", L"-showcase-tempo", L"-showcase-hold"};
    std::set<std::wstring> once;
    for (size_t i = 0; i < kDevSwitchCount; ++i)
        if (kDevSwitches[i].once) once.insert(kDevSwitches[i].sw);
    check(once == expected, "genau diese " + std::to_string(expected.size()) + " Schalter gelten nur einmal");

    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring ini =
        std::wstring(temp) + L"re-silver-launcher-test-" + std::to_wstring(GetCurrentProcessId()) + L".ini";
    auto stored = [&](const wchar_t* key) {
        wchar_t buf[1024] = {};
        GetPrivateProfileStringW(L"launcher", key, L"?", buf, 1024, ini.c_str());
        return std::wstring(buf);
    };
    DeleteFileW(ini.c_str());
    // Eine launcher.ini aus einer Fassung, die noch alles gemerkt hat.
    WritePrivateProfileStringW(L"launcher", L"shot", L"alt.bmp", ini.c_str());
    WritePrivateProfileStringW(L"launcher", L"quit", L"4", ini.c_str());
    WritePrivateProfileStringW(L"launcher", L"background", L"1", ini.c_str());
    WritePrivateProfileStringW(L"launcher", L"mute", L"1", ini.c_str());
    WritePrivateProfileStringW(L"launcher", L"extra", L"-quit-tick 9 -scale 3 -headless", ini.c_str());
    Prefs old;
    read_ini(ini, old);
    check(old.dev[L"-shot"].empty() && old.dev[L"-quit"].empty() && !old.dev.count(L"-background") &&
              old.dev[L"-mute"] == L"1" && old.extra == L"-scale 3",
          "alte Reste werden nicht gelesen, der Rest schon");
    write_ini(ini, old);
    check(
        stored(L"shot") == L"?" && stored(L"quit") == L"?" && stored(L"background") == L"?" && stored(L"mute") == L"1",
        "Speichern entfernt die alten Schlüssel");

    Prefs p;
    p.game_dir = L"C:\\g";
    p.room = L"gno/boilarea";
    for (size_t i = 0; i < kDevSwitchCount; ++i)
        p.dev[kDevSwitches[i].sw] = kDevSwitches[i].kind == DevSwitch::Flag ? L"1" : L"7";
    p.extra = L"-shot \"ein bild.bmp\" -controls modern -autopilot";
    Prefs plain = p;
    plain.dev[L"-showcase"] = L"";
    check(build_command_line(plain).find(L"-shot 7") != std::wstring::npos, "beim Start gehen sie mit");
    write_ini(ini, p);
    Prefs back;
    read_ini(ini, back);
    bool right = true;
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const DevSwitch& s = kDevSwitches[i];
        right = right && (stored(s.key) == L"?") == s.once;
        right = right && back.dev[s.sw] == (s.once ? std::wstring() : p.dev[s.sw]);
    }
    check(right, "ini: jeder Dauerschalter steht darin, kein Einmal-Schalter");
    check(back.game_dir == p.game_dir && back.room == p.room && back.extra == L"-controls modern",
          "Spielordner, Raum und die übrigen weiteren Schalter bleiben");
    check(without_once_switches(L"-scale 2  -controls \"a b\"") == L"-scale 2  -controls \"a b\"",
          "ohne Einmal-Schalter bleibt die Zeile wie getippt");
    DeleteFileW(ini.c_str());
}
