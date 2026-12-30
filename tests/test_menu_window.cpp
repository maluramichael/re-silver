// Internes Menü im echten Fenster (engine/game/internal_menu, window_input, platform/window; docs/module-ablauf.md),
// unsichtbar: Hintergrundmodus (Fenster minimiert ohne Fokus, kein Ton) mit dem Test-Schalter SILVER_MENU_TEST, Tasten
// und Maus als Fensternachrichten (PostMessage), so wie Windows sie schickt. Der Weg ist derselbe wie in
// app/game_shell.cpp: Fenster, WindowInput, InternalMenu::update, bei `consumed` nur zurückgehaltene Eingabe fürs
// Spiel. Die Schleife selbst (GameView, ShellFlow) steckt in silver.exe und ist hier nicht gelinkt: sie prüft
// tools/menu-smoke.py an einem echten Lauf. Filter: menu_window_
#include <windows.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/image.h"
#include "check.h"
#include "core/file.h"
#include "game/game_session.h"
#include "game/internal_menu.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game/window_input.h"
#include "gfx/surface.h"
#include "platform/window.h"
#include "ui/ui_assets.h"
#include "ui/ui_input.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr int kF10 = 0x79;
constexpr int kScreenW = 640, kScreenH = 480;

// Umgebungsvariable setzen und am Ende zurückgeben: alle Tests laufen in einem Prozess.
class EnvOverride {
public:
    EnvOverride(const char* name, const char* value) : name_(name) {
        const char* old = std::getenv(name);
        had_ = old != nullptr;
        if (old) old_ = old;
        set(value);
    }
    ~EnvOverride() { set(had_ ? old_.c_str() : ""); }
    EnvOverride(const EnvOverride&) = delete;
    EnvOverride& operator=(const EnvOverride&) = delete;
    EnvOverride(EnvOverride&&) = delete;
    EnvOverride& operator=(EnvOverride&&) = delete;

private:
    void set(const char* value) const { _putenv((name_ + "=" + value).c_str()); }
    std::string name_, old_;
    bool had_ = false;
};

// ---- Systemmenü: was Windows beim Loslassen von F10 sonst täte ----

struct MenuMessages {
    int key_menu = 0;    // WM_SYSCOMMAND SC_KEYMENU: F10 oder Alt wollen die Menüleiste (das Systemmenü)
    int menu_loops = 0;  // WM_ENTERMENULOOP
    int init_menu = 0;   // WM_INITMENU, WM_INITMENUPOPUP
    int swallowed = 0;   // vom Kontrollfenster verworfene SC_KEYMENU
};
MenuMessages& menu_messages() {
    static MenuMessages m;
    return m;
}

LRESULT CALLBACK watch_proc(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0) {
        const CWPSTRUCT* c = reinterpret_cast<const CWPSTRUCT*>(lp);
        MenuMessages& m = menu_messages();
        if (c->message == WM_SYSCOMMAND && (c->wParam & 0xFFF0) == SC_KEYMENU) ++m.key_menu;
        if (c->message == WM_INITMENU || c->message == WM_INITMENUPOPUP) ++m.init_menu;
        if (c->message == WM_ENTERMENULOOP) {
            ++m.menu_loops;
            EndMenu();  // ein Rückfall bleibt nicht in der Menüschleife hängen, der Test wird rot
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// Haken auf diesem Thread: sieht jede Nachricht, die an ein Fenster dieses Threads geht, auch die von DefWindowProc
// selbst geschickten.
class MenuWatch {
public:
    MenuWatch() : hook_(install()) {}
    ~MenuWatch() {
        if (hook_) UnhookWindowsHookEx(hook_);
    }
    MenuWatch(const MenuWatch&) = delete;
    MenuWatch& operator=(const MenuWatch&) = delete;
    MenuWatch(MenuWatch&&) = delete;
    MenuWatch& operator=(MenuWatch&&) = delete;
    bool installed() const { return hook_ != nullptr; }
    static bool menu_mode_active() {
        GUITHREADINFO gi = {};
        gi.cbSize = sizeof(gi);
        return GetGUIThreadInfo(GetCurrentThreadId(), &gi) && (gi.flags & (GUI_INMENUMODE | GUI_SYSTEMMENUMODE)) != 0;
    }

private:
    static HHOOK install() {
        menu_messages() = MenuMessages();
        return SetWindowsHookExA(WH_CALLWNDPROC, watch_proc, nullptr, GetCurrentThreadId());
    }
    HHOOK hook_;
};

// ---- Tasten und Maus als Nachrichten ----

enum class Sys { No, Yes };

bool extended_key(int vk) {
    return (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE;
}

enum class KeyEdge { Down, Up };

LPARAM key_lparam(int vk, KeyEdge edge) {
    LPARAM lp = 1 | (static_cast<LPARAM>(MapVirtualKeyA(static_cast<UINT>(vk), 0)) << 16);
    if (extended_key(vk)) lp |= 1 << 24;
    if (edge == KeyEdge::Up) lp |= (1 << 30) | static_cast<LPARAM>(0x80000000u);
    return lp;
}

struct ButtonMessages {
    UINT down, up;
    WPARAM flags;
};
constexpr ButtonMessages kLeftButton{WM_LBUTTONDOWN, WM_LBUTTONUP, MK_LBUTTON};
constexpr ButtonMessages kRightButton{WM_RBUTTONDOWN, WM_RBUTTONUP, MK_RBUTTON};

// Ein Fenster mit dem Weg der Schleife. Jede Taste: Drücken, ein Bild, Loslassen, ein Bild (beides in einem Bild
// ginge verloren, die Flanke kommt aus dem Zustand nach dem Abarbeiten der Nachrichten).
struct WinRig {
    EnvOverride background{"SILVER_BACKGROUND", "1"};
    Window win;
    WindowInput input;
    InternalMenu menu;
    Settings settings;
    MenuContext ctx;
    double time = 0;
    InputFrame seen;          // was das Spiel im letzten Bild bekäme
    InputFrame seen_on_down;  // und im Bild des Drückens (die Flanke ist danach vorbei)
    InternalMenu::Result result;
    GameSession* game = nullptr;  // läuft nur, solange das Menü zu ist (wie `game && !menu_on` in der Schleife)

    explicit WinRig(const MenuRun& run) : win("re-silver menu test", kScreenW, kScreenH) {
        win.set_content_size(kScreenW, kScreenH);
        win.set_escape_closes(false);  // wie die Schleife: Esc ist "zurück"
        SendMessageA(win.handle(), WM_ACTIVATE, WA_ACTIVE, 0);
        menu.set_allowed(internal_menu_allowed(run));
    }

    void post(UINT msg, WPARAM wp, LPARAM lp) const { PostMessageA(win.handle(), msg, wp, lp); }
    InternalMenu::Result frame() {
        win.pump_messages();
        InputFrame in;
        in.ui.time = time += 1.0 / 30;
        input.read(win, in, WindowInput::Edges::Yes, settings.left_hand_mouse);
        result = menu.update(in, settings, ctx);
        seen = result.consumed ? InternalMenu::withheld(in) : in;
        if (game && !menu.is_open()) game->tick();
        return result;
    }
    InternalMenu::Result tap(int vk, Sys sys = Sys::No) {
        post(sys == Sys::Yes ? WM_SYSKEYDOWN : WM_KEYDOWN, static_cast<WPARAM>(vk), key_lparam(vk, KeyEdge::Down));
        const InternalMenu::Result down = frame();
        seen_on_down = seen;
        post(sys == Sys::Yes ? WM_SYSKEYUP : WM_KEYUP, static_cast<WPARAM>(vk), key_lparam(vk, KeyEdge::Up));
        frame();
        return down;
    }
    InternalMenu::Result f10() { return tap(kF10, Sys::Yes); }  // F10 schickt Windows als Systemtaste

    InternalMenu::Result click(int x, int y, const ButtonMessages& b) {
        post(WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
        frame();
        post(b.down, b.flags, MAKELPARAM(x, y));
        const InternalMenu::Result r = frame();
        seen_on_down = seen;
        post(b.up, 0, MAKELPARAM(x, y));
        frame();
        return r;
    }
    InternalMenu::Result left_click(int x, int y) { return click(x, y, kLeftButton); }
    InternalMenu::Result right_click(int x, int y) { return click(x, y, kRightButton); }
    int keys_seen_by_game() const {
        int n = 0;
        for (int k = 1; k < 256; ++k) n += seen.ui.key_pressed[k] ? 1 : 0;
        return n;
    }
};

enum class TestSwitch { Off, On };

// Hintergrundmodus, wie ihn -shot und die Tests setzen; mit dem Test-Schalter SILVER_MENU_TEST darf das Menü öffnen.
MenuRun hidden_run(TestSwitch test_switch) {
    MenuRun run;
    run.background = true;
    run.test_switch = test_switch == TestSwitch::On;
    return run;
}

// Das Kontrollfenster für die Messung: gibt F10 an DefWindowProc, wie ein Fenster ohne unsere Behandlung, und verwirft
// den daraus folgenden SC_KEYMENU (sonst startete Windows die Menüschleife).
LRESULT CALLBACK control_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_KEYMENU) {
        ++menu_messages().swallowed;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

HWND create_control_window() {
    WNDCLASSA wc = {};
    wc.lpfnWndProc = &control_proc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "SilverMenuTestControl";
    RegisterClassA(&wc);  // beim zweiten Mal Fehler, in Ordnung
    return CreateWindowA(wc.lpszClassName, "control", WS_OVERLAPPEDWINDOW | WS_SYSMENU, -32000, -32000, 200, 100,
                         nullptr, nullptr, wc.hInstance, nullptr);
}

void drain_messages() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
}

std::string counts() {
    const MenuMessages& m = menu_messages();
    return "SC_KEYMENU " + std::to_string(m.key_menu) + ", Menüschleife " + std::to_string(m.menu_loops) +
           ", INITMENU " + std::to_string(m.init_menu);
}

}  // namespace

// (1) F10 als Systemtaste öffnet das Menü, Pfeile und Enter bedienen es, Esc schließt: im minimierten Fenster ohne
// Fokus.
SILVER_TEST(menu_window_f10_keys) {
    WinRig r(hidden_run(TestSwitch::On));
    check(IsIconic(r.win.handle()) != FALSE && GetForegroundWindow() != r.win.handle(),
          "das Fenster ist minimiert und hat nicht den Fokus");
    check(MonitorFromWindow(r.win.handle(), MONITOR_DEFAULTTONULL) == nullptr || IsIconic(r.win.handle()) != FALSE,
          "und liegt auf keinem Bildschirm");
    check(!r.menu.is_open(), "zu");
    InternalMenu::Result res = r.f10();
    check(r.menu.is_open() && res.consumed, "F10 (WM_SYSKEYDOWN) öffnet das Menü");
    check(r.keys_seen_by_game() == 0 && !r.win.key_down(kF10), "das Spiel sieht davon nichts, F10 hängt nicht");
    r.tap(VK_DOWN);
    r.tap(VK_DOWN);
    check(r.menu.row() == 2, "Pfeil ab (WM_KEYDOWN mit Erweiterungsbit): Zeile 2");
    res = r.tap(VK_RETURN);
    check(!r.settings.menu_auto_close && res.settings_changed && r.keys_seen_by_game() == 0,
          "Enter schaltet Zeile 2 (Pie menu closes), Einstellung sofort geändert");
    r.tap(VK_RIGHT);
    check(r.settings.menu_auto_close, "Pfeil rechts schaltet zurück");
    r.tap('E');
    check(r.menu.tab() == 1, "E: nächster Reiter");
    res = r.tap(VK_ESCAPE);
    check(!r.menu.is_open() && res.consumed, "Esc schließt, gehört noch dem Menü");
    res = r.tap(VK_ESCAPE);
    check(!res.consumed && r.seen_on_down.ui.key(VK_ESCAPE) && r.win.pump_messages(),
          "danach gehört Esc wieder dem Spiel (es sieht ihn), das Fenster bleibt offen");
    r.f10();
    check(r.menu.is_open(), "F10 öffnet wieder");
    r.f10();
    check(!r.menu.is_open(), "F10 schließt");
}

// (2) Ohne den Test-Schalter bleibt das Menü im Hintergrundmodus zu; Autopilot und Eingabefolge auch mit ihm.
SILVER_TEST(menu_window_background_gate) {
    WinRig plain(hidden_run(TestSwitch::Off));
    const InternalMenu::Result res = plain.f10();
    check(!plain.menu.is_open() && !res.consumed, "Hintergrundmodus ohne Schalter: F10 öffnet nichts");
    check(plain.seen_on_down.ui.key(kF10), "F10 geht an das Spiel");
    MenuRun autopilot = hidden_run(TestSwitch::On);
    autopilot.autopilot = true;
    WinRig pilot(autopilot);
    pilot.f10();
    check(!pilot.menu.is_open(), "Autopilot: auch mit Schalter zu");
    MenuRun scripted = hidden_run(TestSwitch::On);
    scripted.scripted = true;
    WinRig script(scripted);
    script.f10();
    check(!script.menu.is_open(), "Eingabefolge: auch mit Schalter zu");
}

// (3) Das Systemmenü geht nie auf: F10 löst keinen SC_KEYMENU und keine Menüschleife aus, nach F10 ist keine
// Menüleiste aktiv, die Pfeile gehen ans Spielmenü. Das Kontrollfenster beweist, dass der Haken es sähe.
SILVER_TEST(menu_window_no_system_menu) {
    const MenuWatch watch;
    check(watch.installed(), "Haken auf den Nachrichten dieses Threads");
    {
        const HWND control = create_control_window();
        check(control != nullptr, "Kontrollfenster ohne unsere F10-Behandlung");
        if (control) {
            PostMessageA(control, WM_SYSKEYDOWN, VK_F10, key_lparam(kF10, KeyEdge::Down));
            PostMessageA(control, WM_SYSKEYUP, VK_F10, key_lparam(kF10, KeyEdge::Up));
            drain_messages();
            check(menu_messages().swallowed >= 1 && menu_messages().key_menu >= 1,
                  "Kontrolle: ohne Behandlung schickt Windows SC_KEYMENU (" + counts() + ")");
            DestroyWindow(control);
        }
    }
    menu_messages() = MenuMessages();
    WinRig r(hidden_run(TestSwitch::On));
    r.f10();
    check(r.menu.is_open() && menu_messages().key_menu == 0 && menu_messages().menu_loops == 0 &&
              menu_messages().init_menu == 0 && !MenuWatch::menu_mode_active(),
          "nach F10: keine Menüleiste, kein SC_KEYMENU (" + counts() + ")");
    r.tap(VK_DOWN);
    check(r.menu.row() == 1 && !MenuWatch::menu_mode_active(), "die Pfeiltasten gehen ans Spielmenü, Zeile 1");
    r.tap(VK_RETURN);
    check(!r.settings.auto_change_weapons && menu_messages().menu_loops == 0,
          "Enter schaltet die Zeile, nicht ein Systemmenü");
    r.f10();
    check(!r.menu.is_open() && menu_messages().key_menu == 0 && !MenuWatch::menu_mode_active(),
          "auch F10 zum Schließen: keine Menüleiste (" + counts() + ")");
}

namespace {

size_t differing_pixels(const Surface& a, const Surface& b, const re::menu::Rect& area) {
    size_t n = 0;
    for (int y = area.y; y < area.y + area.h; ++y)
        for (int x = area.x; x < area.x + area.w; ++x)
            n += a.pixels()[y * a.width() + x] != b.pixels()[y * b.width() + x];
    return n;
}

}  // namespace

// (4) Solange das Menü offen ist, läuft der Spielzustand nicht; danach geht es genau dort weiter (gleicher Zustand wie
// bei einer Sitzung, die dieselbe Zahl Takte ohne Menü lief).
SILVER_TEST_DATA(menu_window_pause_resume) {
    const GameData data(game_dir);
    GameSession live(data), ref(data);
    live.start_in("gno/boilarea", -1, 2);
    ref.start_in("gno/boilarea", -1, 2);
    WinRig r(hidden_run(TestSwitch::On));
    r.game = &live;
    for (int i = 0; i < 12; ++i) r.frame();
    check(live.ticks() == 12, "ohne Menü läuft die Sitzung je Bild einen Takt (" + std::to_string(live.ticks()) + ")");
    r.f10();
    const std::vector<uint8_t> frozen = save_session(live);
    const int64_t frozen_ticks = live.ticks();
    check(r.menu.is_open() && frozen_ticks == 12, "F10: Menü offen, Zustand bei Takt 12 festgehalten");
    int leaked = 0;
    for (const int vk : {VK_DOWN, VK_RETURN, VK_RIGHT, VK_UP, VK_DOWN, VK_LEFT}) {
        r.tap(vk);
        leaked += r.keys_seen_by_game();
        r.frame();
    }
    check(leaked == 0, "die Tasten im Menü erreichen das Spiel nicht (" + std::to_string(leaked) + ")");
    check(live.ticks() == frozen_ticks && save_session(live) == frozen,
          "offen: Takt und Zustand unverändert (" + std::to_string(live.ticks()) + ")");
    r.f10();
    check(!r.menu.is_open(), "F10 schließt");
    for (int i = 0; i < 12; ++i) r.frame();
    check(live.ticks() == 12 + 2 + 12, "danach läuft die Sitzung weiter: 2 Bilder des Schließens und 12 danach (" +
                                           std::to_string(live.ticks()) + " Takte)");
    while (ref.ticks() < live.ticks()) ref.tick();
    check(save_session(ref) == save_session(live),
          "gleicher Zustand wie eine Sitzung, die " + std::to_string(live.ticks()) + " Takte ohne Menü lief");
}

// (5) Das Bild: offen unterscheidet sich das Fenster vom Bild ohne Menü, zu ist es wieder genau das Bild davor.
SILVER_TEST_DATA(menu_window_image) {
    const GameData data(game_dir);
    const ui::UiAssets assets(data);
    const std::vector<uint8_t> file = read_file(data.path("levels/menu.raw"));
    const RawImage title = parse_raw({file.data(), file.size()});
    Surface base(kScreenW, kScreenH);
    base.clear(0);
    base.blit(title.image, title.palette, (kScreenW - title.image.width) / 2, (kScreenH - title.image.height) / 2);
    const re::menu::Rect all{0, 0, kScreenW, kScreenH};

    WinRig r(hidden_run(TestSwitch::On));
    r.menu.set_assets(assets);
    Surface before = base;
    r.menu.draw(before, assets);
    check(differing_pixels(before, base, all) == 0, "zu: das Bild ist das ohne Menü");
    r.f10();
    check(r.menu.is_open(), "F10 hat das Menü geöffnet");
    Surface open = base;
    r.menu.draw(open, assets);
    const re::menu::Rect panel = r.menu.geometry(kScreenW, kScreenH).window;
    const size_t in_panel = differing_pixels(open, base, panel);
    const size_t area = static_cast<size_t>(panel.w) * static_cast<size_t>(panel.h);
    check(panel.w > 0 && in_panel * 100 >= area * 95,
          "im Menürechteck " + std::to_string(panel.w) + "x" + std::to_string(panel.h) + " unterscheiden sich " +
              std::to_string(in_panel) + " von " + std::to_string(area) + " Pixeln");
    check(differing_pixels(open, base, all) > in_panel, "auch außerhalb: der Hintergrund ist abgedunkelt");
    if (const char* shot = std::getenv("SILVER_MENU_SHOT")) open.save_bmp(shot);  // Bildbeleg (docs/images)
    r.tap(VK_ESCAPE);
    Surface after = base;
    r.menu.draw(after, assets);
    check(!r.menu.is_open() && differing_pixels(after, base, all) == 0, "Esc: wieder genau das Bild ohne Menü");
}

// (6) Maus als Fensternachrichten (WM_MOUSEMOVE, WM_LBUTTONDOWN/UP, WM_RBUTTONDOWN/UP): Reiter, Zeilen, Zurück.
SILVER_TEST_DATA(menu_window_mouse) {
    const GameData data(game_dir);
    const ui::UiAssets assets(data);
    WinRig r(hidden_run(TestSwitch::On));
    r.menu.set_assets(assets);
    r.f10();
    re::menu::Layout g = r.menu.geometry(kScreenW, kScreenH);
    const re::menu::Rect sound_tab = g.tabs[2];
    r.left_click(sound_tab.x + sound_tab.w / 2, sound_tab.y + sound_tab.h / 2);
    check(r.menu.tab() == 2 && r.menu.is_open(), "Klick auf den Reiter Sound");
    check(!r.seen_on_down.ui.left_pressed, "der Klick gehört dem Menü, das Spiel sieht ihn nicht");
    g = r.menu.geometry(kScreenW, kScreenH);
    const re::menu::Rect effects = g.rows[0];
    r.left_click(effects.x + effects.w / 4, effects.y + effects.h / 2);
    check(r.settings.sfx_volume == 90, "Klick links der Mitte: Effects um einen Schritt zurück");
    const re::menu::Rect music = g.rows[1];
    r.left_click(music.x + music.w / 4, music.y + music.h / 2);
    check(r.menu.row() == 1 && r.settings.music_volume == 90 && r.settings.sfx_volume == 90,
          "Zeile Music gewählt und geändert");
    r.left_click(music.x + music.w * 3 / 4, music.y + music.h / 2);
    check(r.settings.music_volume == 100, "Klick rechts der Mitte: einen Schritt vor");

    r.left_click(g.window.x - 3, g.window.y - 3);
    check(!r.menu.is_open() && r.result.consumed, "Klick außerhalb schließt; das Loslassen gehört auch noch dem Menü");
    r.frame();
    check(!r.result.consumed && !r.seen.ui.left_released, "danach sieht das Spiel wieder Eingaben, keine halbe Geste");
    r.f10();
    r.right_click(320, 240);
    check(!r.menu.is_open() && r.result.consumed, "Rechtsklick schließt");
}
