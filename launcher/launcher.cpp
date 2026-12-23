// re-silver-launcher.exe: Fenster mit Haken und Feldern für alle Einstellungen und Startschalter von re-silver
// (docs/launcher.md, re-playbook Abschnitt 11). Die Spieleinstellungen schreibt er in silver.ini
// (engine/game/settings.h, derselbe Code wie die Engine), die Startschalter und der Spielordner liegen in launcher.ini
// neben der Exe (Einmal-Schalter nicht, DevSwitch::once).
//   re-silver-launcher.exe                       Fenster
//   re-silver-launcher.exe -background           Fenster minimiert, ohne Fokus (Tests)
//   (ebenso bei SILVER_BACKGROUND=1 und mit -shot)
//   re-silver-launcher.exe -select <n>           Reiter n (0 bis 7) öffnen
//   re-silver-launcher.exe -shot <datei.bmp>     Fensterinhalt (PrintWindow) speichern
//   re-silver-launcher.exe -quit <s>             nach s Sekunden beenden
//   re-silver-launcher.exe -play                 wie "Spielen" nach dem Start
// Jede neue Einstellung der Engine bekommt hier im selben Commit ein Bedienelement, jeder neue Startschalter eine
// Zeile in kDevSwitches (launcher_logic.cpp); tests/test_launcher.cpp prüft beides gegen die Quellen der Engine.
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/settings.h"
#include "game_check.h"
#include "launcher_logic.h"
#include "mods_tab.h"
#include "platform/quiet.h"

using namespace silver;
using namespace silver::launcher;
using namespace silver::game;

namespace {

enum Id {
    IDC_TAB = 100,
    IDC_GAME,
    IDC_BROWSE,
    IDC_STATUS,
    IDC_SKIPINTRO,
    IDC_ORIGINAL,
    IDC_SAVEANY,
    IDC_PARTY,
    IDC_DIALOGUE,
    IDC_ENERGY,
    IDC_AUTOWEAPON,
    IDC_MENUCLOSE,
    IDC_LEFTHAND,
    IDC_BRIGHT,
    IDC_WINMODE,
    IDC_SCALE,
    IDC_INTEGER,
    IDC_BLUR,
    IDC_ASPECT,
    IDC_SHARP,
    IDC_OUTPUT,
    IDC_FILTER,
    IDC_RES,
    IDC_SFX,
    IDC_MUSIC,
    IDC_SPEECH,
    IDC_CONTROLS,
    IDC_MENUKEY,
    IDC_DEVTABS,
    IDC_ROOM,
    IDC_NEWGAME,
    IDC_EXTRA,
    IDC_PLAY,
    IDC_SAVE,
    IDC_EXIT,
    IDC_SWITCH = 200,  // + Zeile in kDevSwitches
    IDC_LABEL = 900
};

constexpr int kPages = 8;
constexpr int kModsPage = 4;    // Reiter Mods (launcher/mods_tab.h)
constexpr int kButtonsY = 498;  // unter den Reitern

struct App {
    HWND wnd = nullptr, tab = nullptr;
    HFONT font = nullptr;
    int dpi = 96;
    std::vector<std::vector<HWND>> pages;
    ModsTab mods_tab;
    Settings settings;
    Prefs prefs;
    std::string ini_path;  // silver.ini, as the engine spells paths: never converted
    std::wstring prefs_path, exe_dir;
    bool autoplay = false;
    int select = 0;
    std::wstring shot;
    double quit = 0;
    bool background = false;
};

App g;

int px(int v) {
    return MulDiv(v, g.dpi, 96);
}

std::wstring widen(const std::string& s) {
    return std::wstring(s.begin(), s.end());
}

std::wstring dir_of(const std::wstring& path) {
    const size_t i = path.find_last_of(L"\\/");
    return i == std::wstring::npos ? L"" : path.substr(0, i);
}

bool exists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring get_text(int id) {
    wchar_t buf[1024] = {};
    GetDlgItemTextW(g.wnd, id, buf, 1024);
    return buf;
}

bool checked(int id) {
    return IsDlgButtonChecked(g.wnd, id) == BST_CHECKED;
}
void set_check(int id, bool v) {
    CheckDlgButton(g.wnd, id, v ? BST_CHECKED : BST_UNCHECKED);
}
int combo_sel(int id) {
    return int(SendDlgItemMessageW(g.wnd, id, CB_GETCURSEL, 0, 0));
}
void combo_set(int id, int v) {
    SendDlgItemMessageW(g.wnd, id, CB_SETCURSEL, WPARAM(v), 0);
}
int slider(int id) {
    return int(SendDlgItemMessageW(g.wnd, id, TBM_GETPOS, 0, 0));
}
void slider_set(int id, int v) {
    SendDlgItemMessageW(g.wnd, id, TBM_SETPOS, TRUE, LPARAM(v));
}

// ---- Bedienelemente anlegen -------------------------------------------------------------------------------------

HWND add(int page, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h,
         int id = IDC_LABEL) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | style, px(x), px(y), px(w), px(h), g.wnd,
                             reinterpret_cast<HMENU>(INT_PTR(id)), nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, WPARAM(g.font), TRUE);
    g.pages[size_t(page)].push_back(c);
    return c;
}

void label(int page, const wchar_t* text, int x, int y, int w = 200) {
    add(page, L"STATIC", text, 0, x, y, w, 16);
}
void check(int page, int id, const wchar_t* text, int x, int y, int w = 380) {
    add(page, L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP, x, y, w, 18, id);
}
void edit(int page, int id, int x, int y, int w) {
    add(page, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, x, y, w, 20, id);
}
void combo(int page, int id, int x, int y, int w, std::initializer_list<const wchar_t*> items) {
    HWND c = add(page, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 200, id);
    for (const wchar_t* s : items) SendMessageW(c, CB_ADDSTRING, 0, LPARAM(s));
}
void trackbar(int page, int id, int x, int y, int w) {
    HWND c = add(page, TRACKBAR_CLASSW, L"", TBS_AUTOTICKS | WS_TABSTOP, x, y, w, 30, id);
    SendMessageW(c, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SendMessageW(c, TBM_SETTICFREQ, 10, 0);
}

// Haken und Felder eines Reiters aus kDevSwitches, ab Höhe y; Rückgabe ist die Höhe darunter.
int build_switches(int page, DevSwitch::Tab tab, int y) {
    int col = 0;
    // Playthrough: ein Feld je Zeile, seine Beschriftungen samt Schalternamen sind zu lang für die halbe Breite.
    const bool one_column = tab == DevSwitch::Playthrough;
    const int label_w = one_column ? 230 : 152;
    auto text = [](const DevSwitch& s) { return std::wstring(s.label) + L" (" + s.sw + L")"; };
    for (size_t i = 0; i < kDevSwitchCount; ++i) {  // erst die Haken, zwei je Zeile
        const DevSwitch& s = kDevSwitches[i];
        if (s.tab != tab || s.kind != DevSwitch::Flag) continue;
        check(page, IDC_SWITCH + int(i), text(s).c_str(), col ? 262 : 12, y, 245);
        col ^= 1;
        if (!col) y += 20;
    }
    if (col) y += 20;
    y += 6;
    col = 0;
    for (size_t i = 0; i < kDevSwitchCount; ++i) {  // dann die Felder: breite allein, schmale zu zweit
        const DevSwitch& s = kDevSwitches[i];
        if (s.tab != tab || s.kind == DevSwitch::Flag) continue;
        const bool wide = s.wide || one_column;
        if (wide && col) y += 24, col = 0;
        const int x = col ? 262 : 12;
        label(page, text(s).c_str(), x, y + 3, label_w);
        edit(page, IDC_SWITCH + int(i), x + label_w + 3, y, wide ? 487 - label_w : 85);
        if (wide) {
            y += 24;
        } else {
            col ^= 1;
            if (!col) y += 24;
        }
    }
    return col ? y + 24 : y;
}

// "Automatic" und die Bildschirmmodi des Rechners ab 640x480.
void fill_resolutions() {
    std::set<std::pair<int, int>> modes;
    DEVMODEW m = {};
    m.dmSize = sizeof(m);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &m); ++i)
        if (m.dmPelsWidth >= 640 && m.dmPelsHeight >= 480) modes.emplace(int(m.dmPelsWidth), int(m.dmPelsHeight));
    SendDlgItemMessageW(g.wnd, IDC_RES, CB_ADDSTRING, 0, LPARAM(L"Automatic"));
    for (const auto& s : modes) {
        const std::wstring t = std::to_wstring(s.first) + L"x" + std::to_wstring(s.second);
        SendDlgItemMessageW(g.wnd, IDC_RES, CB_ADDSTRING, 0, LPARAM(t.c_str()));
    }
}

void build_controls() {
    g.pages.assign(kPages, {});
    // Reiter 0: Spiel
    label(0, L"Silver folder (with silver.exe and the silver subfolder):", 12, 8, 400);
    edit(0, IDC_GAME, 12, 26, 330);
    add(0, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 350, 25, 80, 22, IDC_BROWSE);
    add(0, L"STATIC", L"", 0, 12, 50, 470, 16, IDC_STATUS);
    check(0, IDC_SKIPINTRO, L"Skip the intro movies (logo and intro) at start", 12, 76);
    check(0, IDC_SAVEANY, L"Allow saving anywhere (the original only at the chronicler)", 12, 98);
    check(0, IDC_ENERGY, L"Energy bars always visible (off: only in battles)", 12, 120);
    check(0, IDC_AUTOWEAPON, L"Change to the next ranged weapon when out of ammunition", 12, 142);
    check(0, IDC_MENUCLOSE, L"Close the pie menu after a selection", 12, 164);
    check(0, IDC_LEFTHAND, L"Left hand mouse (swap the mouse buttons)", 12, 186);
    label(0, L"Dialogue:", 12, 214, 70);
    combo(0, IDC_DIALOGUE, 90, 210, 140, {L"Text", L"Speech", L"Text and speech"});
    label(0, L"Brightness:", 250, 214, 70);
    trackbar(0, IDC_BRIGHT, 320, 206, 170);
    check(0, IDC_ORIGINAL, L"Original mode (no additions: save at the chronicler, intro, classic controls)", 12, 240,
          500);
    check(0, IDC_PARTY, L"Unlimited party (the original: David and two companions)", 12, 262);
    // Reiter 1: Grafik
    label(1, L"Window mode:", 12, 16, 100);
    combo(1, IDC_WINMODE, 120, 12, 220, {L"Window", L"Borderless fullscreen", L"Fullscreen (changes screen mode)"});
    label(1, L"Window size:", 12, 48, 100);
    combo(1, IDC_SCALE, 120, 44, 220,
          {L"Largest that fits", L"1x (640 x 480)", L"2x (1280 x 960)", L"3x (1920 x 1440)", L"4x"});
    check(1, IDC_INTEGER, L"Scale by whole numbers only (sharp pixels)", 12, 80);
    check(1, IDC_BLUR, L"Blurred borders (off: black)", 12, 102);
    label(1, L"Picture:", 12, 134, 100);
    combo(1, IDC_ASPECT, 120, 130, 300,
          {L"4:3 (original)", L"16:9: wide rooms show more", L"16:10: wide rooms show more"});
    label(1, L"Sharp figures:", 12, 166, 100);
    combo(1, IDC_SHARP, 120, 162, 300,
          {L"Off", L"Automatic: follows the window height", L"2x: render characters at double resolution",
           L"3x: triple resolution", L"4x: quadruple resolution"});
    label(1, L"Output:", 12, 198, 100);
    combo(1, IDC_OUTPUT, 120, 194, 300,
          {L"GDI (works everywhere)", L"Direct3D 9: the graphics card scales (borders black)"});
    label(1, L"Scaling:", 12, 230, 100);
    combo(1, IDC_FILTER, 120, 226, 300, {L"Sharp pixels", L"Smooth (Direct3D 9 only)"});
    label(1, L"Resolution:", 12, 262, 100);
    add(1, L"COMBOBOX", L"", CBS_DROPDOWN | WS_VSCROLL | WS_TABSTOP, 120, 258, 220, 200, IDC_RES);
    fill_resolutions();
    label(1, L"Window size and fullscreen mode, or type 2560x1080.", 120, 284, 390);
    label(1, L"Alt+Enter switches window and fullscreen in the game and is saved.", 12, 310, 470);
    // Reiter 2: Steuerung
    label(2, L"Controls:", 12, 16, 100);
    combo(2, IDC_CONTROLS, 120, 12, 220, {L"Classic (manual, Ctrl and mouse)", L"Modern (WASD and action keys)"});
    label(2, L"Menu key:", 12, 48, 100);
    combo(2, IDC_MENUKEY, 120, 44, 220, {});
    for (const int vk : menu_key_choices()) {
        const std::string name = key_name(vk);
        SendDlgItemMessageW(g.wnd, IDC_MENUKEY, CB_ADDSTRING, 0, LPARAM(widen(name).c_str()));
    }
    label(2, L"Opens the in-game menu with the settings (Esc stays the game menu of the original).", 12, 76, 490);
    // Reiter 3: Ton
    label(3, L"Effects", 12, 16, 100);
    trackbar(3, IDC_SFX, 120, 10, 300);
    label(3, L"Music", 12, 56, 100);
    trackbar(3, IDC_MUSIC, 120, 50, 300);
    label(3, L"Speech", 12, 96, 100);
    trackbar(3, IDC_SPEECH, 120, 90, 300);
    // Reiter 4: Mods (launcher/mods_tab.cpp)
    g.pages[kModsPage] = g.mods_tab.create(g.wnd, g.font, g.dpi);
    // Reiter 5: Entwickler
    const int y = build_switches(5, DevSwitch::Developer, 8);
    check(5, IDC_DEVTABS, L"Developer tabs in the in-game menu (never in original mode)", 12, y);
    label(5, L"More switches:", 12, y + 27, 150);
    edit(5, IDC_EXTRA, 167, y + 24, 335);
    label(5, L"Capture, input, autopilot, snapshot and speed switches are not saved.", 12, y + 48, 490);
    // Reiter 6: Startzustand
    label(6, L"Room area/name (-game)", 12, 11, 152);
    edit(6, IDC_ROOM, 167, 8, 160);
    check(6, IDC_NEWGAME, L"Start in the game, without menus (-game)", 12, 34, 400);
    build_switches(6, DevSwitch::Start, 58);
    // Reiter 7: Durchspiel-Lauf, eigener Reiter, weil Developer sonst höher als das Fenster wäre
    build_switches(7, DevSwitch::Playthrough, 8);
    // Knöpfe unter allen Reitern
    HWND b;
    b = CreateWindowExW(0, L"BUTTON", L"Play", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP, px(250),
                        px(kButtonsY), px(80), px(26), g.wnd, reinterpret_cast<HMENU>(INT_PTR(IDC_PLAY)), nullptr,
                        nullptr);
    SendMessageW(b, WM_SETFONT, WPARAM(g.font), TRUE);
    b = CreateWindowExW(0, L"BUTTON", L"Save", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, px(340),
                        px(kButtonsY), px(80), px(26), g.wnd, reinterpret_cast<HMENU>(INT_PTR(IDC_SAVE)), nullptr,
                        nullptr);
    SendMessageW(b, WM_SETFONT, WPARAM(g.font), TRUE);
    b = CreateWindowExW(0, L"BUTTON", L"Exit", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, px(430),
                        px(kButtonsY), px(80), px(26), g.wnd, reinterpret_cast<HMENU>(INT_PTR(IDC_EXIT)), nullptr,
                        nullptr);
    SendMessageW(b, WM_SETFONT, WPARAM(g.font), TRUE);
}

void show_page(int n) {
    for (size_t i = 0; i < g.pages.size(); ++i)
        for (HWND c : g.pages[i]) silver::quiet::show(c, int(i) == n ? SW_SHOWNA : SW_HIDE);
}

// ---- Werte zwischen Einstellungen und Bedienelementen -----------------------------------------------------------

void game_status() {
    const std::wstring dir = get_text(IDC_GAME);
    std::wstring t;
    if (dir.empty()) {
        t = L"No folder chosen.";
    } else {
        const setup::GameCheck c = setup::check_game_dir(dir);
        if (c.state == setup::GameState::Missing)
            t = L"Not a Silver folder (missing: " + c.missing + L").";
        else if (c.state == setup::GameState::Known)
            t = L"Found: " + c.version + L".";
        else
            t = L"Silver data found, version not known to re-silver.";
    }
    SetDlgItemTextW(g.wnd, IDC_STATUS, t.c_str());
}

void settings_to_controls() {
    const Settings& s = g.settings;
    set_check(IDC_SKIPINTRO, s.skip_intro);
    set_check(IDC_ORIGINAL, s.original_mode);
    set_check(IDC_SAVEANY, s.save_anywhere);
    set_check(IDC_PARTY, s.unlimited_party);
    set_check(IDC_ENERGY, s.energy_always);
    set_check(IDC_AUTOWEAPON, s.auto_change_weapons);
    set_check(IDC_MENUCLOSE, s.menu_auto_close);
    set_check(IDC_LEFTHAND, s.left_hand_mouse);
    combo_set(IDC_DIALOGUE, int(s.dialogue));
    slider_set(IDC_BRIGHT, s.brightness);
    combo_set(IDC_WINMODE, !s.fullscreen ? 0 : s.fullscreen_exclusive ? 2 : 1);
    combo_set(IDC_SCALE, s.window_scale < 0 ? 0 : s.window_scale > 4 ? 4 : s.window_scale);
    set_check(IDC_INTEGER, s.integer_scaling);
    combo_set(IDC_ASPECT, int(s.aspect));
    combo_set(IDC_SHARP, s.sharp == 0 ? 1 : s.sharp > 1 ? s.sharp : 0);
    combo_set(IDC_OUTPUT, s.direct3d ? 1 : 0);
    combo_set(IDC_FILTER, s.filter == Settings::Filter::Smooth ? 1 : 0);
    set_check(IDC_BLUR, s.blur_borders);
    const bool sized = s.output_width > 0 && s.output_height > 0;
    SetDlgItemTextW(
        g.wnd, IDC_RES,
        sized ? (std::to_wstring(s.output_width) + L"x" + std::to_wstring(s.output_height)).c_str() : L"Automatic");
    slider_set(IDC_SFX, s.sfx_volume);
    slider_set(IDC_MUSIC, s.music_volume);
    slider_set(IDC_SPEECH, s.speech_volume);
    combo_set(IDC_CONTROLS, s.controls == Settings::ControlScheme::Modern ? 1 : 0);
    const std::vector<int>& keys = menu_key_choices();
    combo_set(IDC_MENUKEY, int(std::find(keys.begin(), keys.end(), s.menu_key) - keys.begin()));
    set_check(IDC_DEVTABS, s.developer_tabs);
}

void controls_to_settings() {
    Settings& s = g.settings;
    s.skip_intro = checked(IDC_SKIPINTRO);
    s.original_mode = checked(IDC_ORIGINAL);
    s.save_anywhere = checked(IDC_SAVEANY);
    s.unlimited_party = checked(IDC_PARTY);
    s.energy_always = checked(IDC_ENERGY);
    s.auto_change_weapons = checked(IDC_AUTOWEAPON);
    s.menu_auto_close = checked(IDC_MENUCLOSE);
    s.left_hand_mouse = checked(IDC_LEFTHAND);
    s.dialogue = Settings::Dialogue(std::max(0, std::min(2, combo_sel(IDC_DIALOGUE))));
    s.brightness = slider(IDC_BRIGHT);
    const int mode = combo_sel(IDC_WINMODE);
    s.fullscreen = mode > 0;
    s.fullscreen_exclusive = mode == 2;
    s.window_scale = std::max(0, combo_sel(IDC_SCALE));
    s.integer_scaling = checked(IDC_INTEGER);
    s.aspect = Settings::Aspect(std::max(0, combo_sel(IDC_ASPECT)));
    const int sharp_sel = std::max(0, combo_sel(IDC_SHARP));
    s.sharp = sharp_sel == 0 ? 1 : sharp_sel == 1 ? 0 : sharp_sel;
    s.direct3d = combo_sel(IDC_OUTPUT) == 1;
    s.filter = combo_sel(IDC_FILTER) == 1 ? Settings::Filter::Smooth : Settings::Filter::Pixel;
    s.blur_borders = checked(IDC_BLUR);
    std::string res;  // nur Ziffern und x zählen, alles andere (auch "Automatic") heißt automatisch
    for (const wchar_t c : get_text(IDC_RES)) res += c < 128 ? char(c) : '?';
    s.output_width = s.output_height = 0;
    parse_resolution(res, s.output_width, s.output_height);
    s.sfx_volume = slider(IDC_SFX);
    s.music_volume = slider(IDC_MUSIC);
    s.speech_volume = slider(IDC_SPEECH);
    s.controls = combo_sel(IDC_CONTROLS) == 1 ? Settings::ControlScheme::Modern : Settings::ControlScheme::Classic;
    const int key = combo_sel(IDC_MENUKEY);
    if (key >= 0 && key < int(menu_key_choices().size())) s.menu_key = menu_key_choices()[size_t(key)];
    s.developer_tabs = checked(IDC_DEVTABS);
}

void prefs_to_controls() {
    const Prefs& p = g.prefs;
    SetDlgItemTextW(g.wnd, IDC_GAME, p.game_dir.c_str());
    SetDlgItemTextW(g.wnd, IDC_ROOM, p.room.c_str());
    set_check(IDC_NEWGAME, p.new_game);
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const DevSwitch& s = kDevSwitches[i];
        const auto it = p.dev.find(s.sw);
        const std::wstring v = it == p.dev.end() ? std::wstring() : it->second;
        if (s.kind == DevSwitch::Flag)
            set_check(IDC_SWITCH + int(i), v == L"1");
        else
            SetDlgItemTextW(g.wnd, IDC_SWITCH + int(i), v.c_str());
    }
    SetDlgItemTextW(g.wnd, IDC_EXTRA, p.extra.c_str());
}

void controls_to_prefs() {
    Prefs& p = g.prefs;
    p.game_dir = get_text(IDC_GAME);
    p.room = get_text(IDC_ROOM);
    p.new_game = checked(IDC_NEWGAME);
    for (size_t i = 0; i < kDevSwitchCount; ++i) {
        const DevSwitch& s = kDevSwitches[i];
        const int id = IDC_SWITCH + int(i);
        p.dev[s.sw] = s.kind == DevSwitch::Flag ? (checked(id) ? L"1" : L"") : get_text(id);
    }
    p.extra = get_text(IDC_EXTRA);
}

// launcher.ini: Spielordner und Startschalter (read_ini/write_ini, ohne die Einmal-Schalter).
void load_prefs() {
    read_ini(g.prefs_path, g.prefs);
    if (g.prefs.game_dir.empty()) g.prefs.game_dir = setup::find_gog_dir();
}

void save_all() {
    controls_to_settings();
    controls_to_prefs();
    std::wstring failed;
    try {
        save_settings(g.ini_path, g.settings);
    } catch (const std::exception&) {
        failed = L"silver.ini";
    }
    if (!write_ini(g.prefs_path, g.prefs)) failed += failed.empty() ? L"launcher.ini" : L" and launcher.ini";
    if (!failed.empty()) {
        const std::wstring text =
            L"Could not write " + failed + L" next to the launcher.\nIs the folder write-protected?";
        silver::quiet::message(g.wnd, text.c_str(), L"re-silver", MB_ICONWARNING);
    }
    if (!g.mods_tab.save())
        silver::quiet::message(g.wnd, L"Could not write mods\\load_order.txt.", L"re-silver", MB_ICONWARNING);
}

void play() {
    save_all();
    std::wstring exe = g.exe_dir + L"\\re-silver.exe";
    if (!exists(exe)) exe = g.exe_dir + L"\\silver.exe";
    if (!exists(exe)) {
        silver::quiet::message(g.wnd, L"re-silver.exe was not found next to the launcher.", L"re-silver", MB_ICONERROR);
        return;
    }
    Prefs p = g.prefs;
    if (p.room.size() && !valid_room(p.room)) {
        silver::quiet::message(g.wnd, L"The start room must look like gno/boilarea.", L"re-silver", MB_ICONWARNING);
        return;
    }
    std::wstring cmd = L"\"" + exe + L"\" " + build_command_line(p);
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    if (g.background) si.dwFlags = STARTF_USESHOWWINDOW, si.wShowWindow = SW_HIDE;
    silver::quiet::stay_visible();  // der Launcher schließt sich, ein Spiel ohne Fenster könnte niemand beenden
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, g.exe_dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        PostMessageW(g.wnd, WM_CLOSE, 0, 0);
    } else {
        silver::quiet::message(g.wnd, L"Could not start re-silver.", L"re-silver", MB_ICONERROR);
    }
}

void browse() {
    BROWSEINFOW bi = {};
    bi.hwndOwner = g.wnd;
    bi.lpszTitle = L"Select the Silver folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH] = {};
    if (SHGetPathFromIDListW(pidl, path)) {
        SetDlgItemTextW(g.wnd, IDC_GAME, path);
        game_status();
    }
    CoTaskMemFree(pidl);
}

// PrintWindow in eine 24-Bit-BMP (Test: das Fenster wird unsichtbar aufgenommen).
bool save_shot(HWND w, const std::wstring& file) {
    RECT r;
    GetClientRect(w, &r);
    const int W = r.right, H = r.bottom;
    HDC dc = GetDC(w);
    HDC mem = CreateCompatibleDC(dc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    PrintWindow(w, mem, PW_CLIENTONLY);
    const int stride = (W * 3 + 3) & ~3;
    BITMAPFILEHEADER fh = {};
    fh.bfType = 0x4d42;
    fh.bfOffBits = sizeof(fh) + sizeof(bi.bmiHeader);
    fh.bfSize = fh.bfOffBits + DWORD(stride * H);
    bi.bmiHeader.biHeight = -H;
    FILE* f = _wfopen(file.c_str(), L"wb");
    bool ok = f != nullptr;
    if (f) {
        // BMP speichert unten nach oben: Höhe negativ lassen und Zeilen so schreiben, wie das DIB sie hat.
        ok = fwrite(&fh, sizeof(fh), 1, f) == 1 && fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, f) == 1 &&
             fwrite(bits, size_t(stride) * size_t(H), 1, f) == 1;
        fclose(f);
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(w, dc);
    return ok;
}

// WM_COMMAND: true, wenn der Launcher die Nachricht bearbeitet hat.
bool on_command(HWND w, WPARAM wp) {
    switch (LOWORD(wp)) {
        case IDC_BROWSE:
            browse();
            return true;
        case IDC_GAME:
            if (HIWORD(wp) == EN_CHANGE) game_status();
            return true;
        case IDC_PLAY:
            play();
            return true;
        case IDC_SAVE:
            save_all();
            return true;
        case IDC_EXIT:
            PostMessageW(w, WM_CLOSE, 0, 0);
            return true;
        case IDC_ORIGINAL:
            if (HIWORD(wp) == BN_CLICKED) g.mods_tab.set_original_mode(checked(IDC_ORIGINAL));
            return true;
        default:
            return g.mods_tab.on_command(LOWORD(wp));
    }
}

LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_COMMAND:
            if (on_command(w, wp)) return 0;
            break;
        case WM_NOTIFY: {
            const NMHDR* h = reinterpret_cast<const NMHDR*>(lp);
            if (h->idFrom == IDC_MODS_LIST) return g.mods_tab.on_notify(lp);
            if (h->idFrom == IDC_TAB && h->code == TCN_SELCHANGE) show_page(TabCtrl_GetCurSel(g.tab));
            break;
        }
        case WM_TIMER:
            if (wp == 1) {
                KillTimer(w, 1);
                if (!g.shot.empty()) save_shot(w, g.shot);
                if (g.quit > 0) SetTimer(w, 2, UINT(g.quit * 1000), nullptr);
                if (g.autoplay) play();
            } else if (wp == 2) {
                PostMessageW(w, WM_CLOSE, 0, 0);
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(w);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(w, m, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_TAB_CLASSES | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&icc);
    CoInitialize(nullptr);
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"-background")
            g.background = true;
        else if (a == L"-select" && i + 1 < argc)
            g.select = _wtoi(argv[++i]);
        else if (a == L"-shot" && i + 1 < argc)
            g.shot = argv[++i];
        else if (a == L"-quit" && i + 1 < argc)
            g.quit = _wtof(argv[++i]);
        else if (a == L"-play")
            g.autoplay = true;
    }
    // Wie das Spiel: SILVER_BACKGROUND und ein Bildbeleg (-shot) zeigen kein Fenster auf dem Bildschirm.
    g.background = g.background || !g.shot.empty() || silver::quiet::on();
    if (g.background) silver::quiet::enter();  // gilt auch für das Spiel, das -play startet
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    g.exe_dir = dir_of(self);
    g.prefs_path = g.exe_dir + L"\\launcher.ini";
    g.ini_path = default_settings_path();
    // Hintergrundlauf: die ini des Spielers nicht lesen oder schreiben (re-playbook Abschnitt 18).
    try {
        g.settings = g.background ? Settings() : load_settings(g.ini_path);
    } catch (const std::exception&) {
        silver::quiet::message(nullptr, L"Could not read silver.ini, using the defaults.", L"re-silver",
                               MB_ICONWARNING);
    }
    g.dpi = GetDeviceCaps(GetDC(nullptr), LOGPIXELSX);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"ReSilverLauncher";
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1));
    RegisterClassW(&wc);
    RECT r = {0, 0, px(528), px(536)};
    AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    // -background: außerhalb des Bildschirms, ohne Taskleistenknopf und Fokus (PrintWindow braucht ein nicht
    // minimiertes Fenster).
    const int pos = g.background ? -32000 : CW_USEDEFAULT;
    g.wnd = CreateWindowExW(g.background ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0, wc.lpszClassName, L"re-silver",
                            WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, pos, pos, r.right - r.left,
                            r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    NONCLIENTMETRICSW ncm = {sizeof(ncm)};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    g.font = CreateFontIndirectW(&ncm.lfMessageFont);

    g.tab = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP, px(6), px(6),
                            px(516), px(484), g.wnd, reinterpret_cast<HMENU>(INT_PTR(IDC_TAB)), inst, nullptr);
    SendMessageW(g.tab, WM_SETFONT, WPARAM(g.font), TRUE);
    const wchar_t* names[kPages] = {L"Game", L"Graphics",  L"Controls",    L"Sound",
                                    L"Mods", L"Developer", L"Start state", L"Playthrough"};
    for (int i = 0; i < kPages; ++i) {
        TCITEMW it = {};
        it.mask = TCIF_TEXT;
        it.pszText = const_cast<wchar_t*>(names[i]);
        TabCtrl_InsertItem(g.tab, i, &it);
    }
    build_controls();
    // Die Seiten liegen im Rahmen des Reiters: Koordinaten der Elemente sind relativ zum Fenster, also unter die
    // Reiterleiste schieben.
    RECT tabr;
    GetClientRect(g.tab, &tabr);
    TabCtrl_AdjustRect(g.tab, FALSE, &tabr);
    for (auto& page : g.pages)
        for (HWND c : page) {
            RECT cr;
            GetWindowRect(c, &cr);
            POINT p = {cr.left, cr.top};
            ScreenToClient(g.wnd, &p);
            SetWindowPos(c, nullptr, p.x + px(6) + tabr.left, p.y + px(6) + tabr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        }
    load_prefs();
    settings_to_controls();
    prefs_to_controls();
    g.mods_tab.reload();
    g.mods_tab.set_original_mode(g.settings.original_mode);
    game_status();
    g.select = std::max(0, std::min(kPages - 1, g.select));
    TabCtrl_SetCurSel(g.tab, g.select);
    show_page(g.select);
    silver::quiet::show(g.wnd, g.background ? SW_SHOWNOACTIVATE : SW_SHOW);
    SetTimer(g.wnd, 1, 400, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(g.wnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return 0;
}
