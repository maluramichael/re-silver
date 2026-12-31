// Automatische Tests für Anzeige und Steuerung, unsichtbar und ohne Spieldaten (re-playbook HANDBUCH.md Abschnitt 22,
// Vorlage templates/tests/test_display.cpp). Weggelassen, weil re-silver es nicht hat: Mausrad, Kamera-Drehung
// (vorgerenderte Räume), D3D9-Geräteverlust (GDI).
//
// Alle Fälle laufen im Hintergrundmodus (SILVER_BACKGROUND=1, setzt der Test selbst): Fenster offscreen ohne Fokus,
// Eingaben per SendMessage an genau dieses Fenster. Fenstermodi, exklusives Vollbild und Mausfang werden dort nur
// durchgespielt und vorgemerkt (Window::planned_rect, exclusive_width, clip_rect); kein ClipCursor, kein
// Moduswechsel (nur CDS_TEST). Geprüft wird also die Entscheidung, und dass nichts systemweit geändert wurde.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "gdi_picture.h"
#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/window.h"

using namespace silver;
using silver::test::check;

namespace {

void background_on() {
    _putenv("SILVER_BACKGROUND=1");
}

// Faktor wie im Handbuch: Bildbreite durch Quellbreite (gebrochen, wenn weder auf- noch abrunden passt).
double scale_for(int src_w, int src_h, int w, int h) {
    return double(fit_view(src_w, src_h, w, h, true).w) / src_w;
}

bool close_to(double a, double b) {
    return a - b < 0.002 && b - a < 0.002;
}

RECT monitor_of(HWND h) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcMonitor;
}

bool same(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

std::string str(const RECT& r) {
    return std::to_string(r.left) + "," + std::to_string(r.top) + "-" + std::to_string(r.right) + "," +
           std::to_string(r.bottom);
}

// Gemeinsamer Anfangszustand: Fenster 640x480 für ein 640x480-Bild, aktiviert (wie vorne).
struct TestWindow {
    Window w;
    TestWindow() : w("re-silver test", 640, 480) {
        w.set_content_size(640, 480);
        SendMessageA(w.handle(), WM_ACTIVATE, WA_ACTIVE, 0);
    }
    LRESULT send(UINT m, WPARAM wp = 0, LPARAM lp = 0) { return SendMessageA(w.handle(), m, wp, lp); }
    bool clip(RECT& r) {
        w.set_mouse_confined(want);
        return w.clip_rect(r);
    }
    bool want = true;
};

}  // namespace

// 1. Skalierung: Tabelle aus Abschnitt 22 (10-%-Regel und 25-%-Grenze), beide Spalten.
SILVER_TEST(display_scale_table) {
    struct Case {
        int w, h;
        double s640, s1024;
    };
    const Case cases[] = {
        {800, 600, 1, 0.78125},   {1280, 720, 1.5, 0.9375}, {1366, 768, 1.6, 1},      {1600, 900, 2, 1},
        {1920, 1080, 2, 1.40625}, {2000, 855, 1.78125, 1},  {2560, 1080, 2, 1.40625}, {2560, 1440, 3, 2},
        {3440, 1440, 3, 2},       {3840, 2160, 4, 3},
    };
    for (const Case& c : cases) {
        const double a = scale_for(640, 480, c.w, c.h), b = scale_for(1024, 768, c.w, c.h);
        const std::string n = std::to_string(c.w) + "x" + std::to_string(c.h);
        check(close_to(a, c.s640),
              n + ": 640x480 Faktor " + std::to_string(a) + ", erwartet " + std::to_string(c.s640));
        // Gebrochene Faktoren runden auf ganze Pixel: 1,40625 x 1024 = 1440.
        check(close_to(b, c.s1024),
              n + ": 1024x768 Faktor " + std::to_string(b) + ", erwartet " + std::to_string(c.s1024));
    }
}

// 2. Maus zurück: Bildschirmpunkt (WM_MOUSEMOVE im randlosen Fenster) landet auf derselben Stelle im Bild.
SILVER_TEST(display_mouse_roundtrip) {
    background_on();
    TestWindow t;
    t.w.set_mode(WindowMode::Borderless);
    const ViewRect v = fit_view(640, 480, t.w.width(), t.w.height(), true);
    // Mitte des Bildpixels (100, 50), auch bei gebrochenem Faktor.
    const int sx = v.x + (201 * v.w) / (2 * 640), sy = v.y + (101 * v.h) / (2 * 480);
    t.send(WM_MOUSEMOVE, 0, MAKELPARAM(sx, sy));
    int x = 0, y = 0;
    t.w.mouse_in(640, 480, x, y);
    check(x == 100 && y == 50, "randlos " + std::to_string(t.w.width()) + "x" + std::to_string(t.w.height()) +
                                   ": Maus trifft (100, 50), ist (" + std::to_string(x) + ", " + std::to_string(y) +
                                   ")");
    t.send(WM_MOUSEMOVE, 0, MAKELPARAM(0, 0));
    t.w.mouse_in(640, 480, x, y);
    check(x == 0 && y == 0, "Rand außerhalb des Bildes: auf (0, 0) geklemmt");
}

// Card 5725: the game sets the pointer (ring menu near an edge). In the background only the position it reads.
SILVER_TEST(display_set_pointer) {
    background_on();
    Window w("re-silver test", 960, 720);
    w.set_content_size(640, 480);
    POINT before = {}, after = {};
    const bool known = GetCursorPos(&before) != 0;
    w.set_mouse_in(640, 480, 100, 380);
    int x = 0, y = 0;
    w.mouse_in(640, 480, x, y);
    check(w.mouse_seen() && x == 100 && y == 380,
          "pointer set to 100,380, is " + std::to_string(x) + "," + std::to_string(y));
    if (known && GetCursorPos(&after)) check(before.x == after.x && before.y == after.y, "the real pointer stays");
}

// Card 5598: at factor 1.5 a click on a button edge hits the image pixel that is shown there.
SILVER_TEST(display_mouse_pixel_centre) {
    background_on();
    Window w("re-silver test", 960, 720);
    w.set_content_size(640, 480);
    check(w.width() == 960 && w.height() == 720, "window 960x720, factor 1.5");
    const int cases[][4] = {{149, 74, 99, 49}, {150, 75, 100, 50}, {151, 76, 101, 51}};
    for (const auto& c : cases) {
        SendMessageA(w.handle(), WM_MOUSEMOVE, 0, MAKELPARAM(c[0], c[1]));
        int x = 0, y = 0;
        w.mouse_in(640, 480, x, y);
        check(x == c[2] && y == c[3], "window " + std::to_string(c[0]) + "," + std::to_string(c[1]) + " hits " +
                                          std::to_string(x) + "," + std::to_string(y));
    }
}

// 3. Fenster und randlos: Stil und Lage (vorgemerkt), zurück mit alter Zeichenfläche. Exklusiv nur mit CDS_TEST.
SILVER_TEST(display_window_modes) {
    background_on();
    TestWindow t;
    DEVMODEA before = {};
    before.dmSize = sizeof(before);
    EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &before);
    const RECT mon = monitor_of(t.w.handle());

    t.w.set_mode(WindowMode::Borderless);
    check((t.w.planned_style() & WS_POPUP) && !(t.w.planned_style() & WS_CAPTION),
          "randlos: WS_POPUP ohne Titelleiste");
    check(same(t.w.planned_rect(), mon), "randlos: deckt den Monitor (" + str(t.w.planned_rect()) + ")");
    check(t.w.width() == mon.right - mon.left && t.w.height() == mon.bottom - mon.top,
          "randlos: Zeichenfläche = Monitor");

    t.w.set_mode(WindowMode::Windowed);
    check((t.w.planned_style() & WS_CAPTION) != 0, "Fenster: mit Titelleiste");
    check(t.w.width() == 640 && t.w.height() == 480, "Fenster: alte Zeichenfläche 640x480 (" +
                                                         std::to_string(t.w.width()) + "x" +
                                                         std::to_string(t.w.height()) + ")");

    t.w.set_mode(WindowMode::Exclusive);
    const int ew = t.w.exclusive_width(), eh = t.w.exclusive_height();
    check(ew == 0 || (ew % 640 == 0 && eh == ew / 640 * 480 && ew <= mon.right - mon.left),
          "exklusiv: Modus 640·k x 480·k bis zur Desktopgröße oder keiner (" + std::to_string(ew) + "x" +
              std::to_string(eh) + ")");
    DEVMODEA after = {};
    after.dmSize = sizeof(after);
    EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &after);
    check(after.dmPelsWidth == before.dmPelsWidth && after.dmPelsHeight == before.dmPelsHeight,
          "exklusiv im Test: Bildschirmmodus unverändert");
    t.w.set_mode(WindowMode::Windowed);
}

// 4. Alt+Enter: einmal umschalten, gehalten nicht nochmal, Enter keine Taste, WM_SYSCHAR verschluckt, Enter allein
//    bleibt Taste; zurück ins Fenster; exklusiv, wenn so eingestellt.
SILVER_TEST(display_alt_enter) {
    background_on();
    TestWindow t;
    const LPARAM alt = LPARAM(1) << 29, repeat = LPARAM(1) << 30;
    t.send(WM_SYSKEYDOWN, VK_RETURN, alt);
    check(t.w.mode() == WindowMode::Borderless && t.w.take_mode_changed(), "Alt+Enter: randlos, Änderung gemeldet");
    check(!t.w.key_down(VK_RETURN), "Enter von Alt+Enter ist keine Taste");
    t.send(WM_SYSKEYDOWN, VK_RETURN, alt | repeat);
    check(t.w.mode() == WindowMode::Borderless && !t.w.take_mode_changed(), "gehalten: kein zweites Umschalten");
    check(t.send(WM_SYSCHAR, VK_RETURN, alt) == 0, "WM_SYSCHAR mit Enter verschluckt (kein Warnton)");
    t.send(WM_SYSKEYDOWN, VK_RETURN, alt);
    check(t.w.mode() == WindowMode::Windowed && t.w.take_mode_changed(), "nochmal Alt+Enter: zurück ins Fenster");
    t.send(WM_KEYDOWN, VK_RETURN, 0);
    check(t.w.key_down(VK_RETURN), "Enter allein bleibt eine Taste");
    t.send(WM_KEYUP, VK_RETURN, 0);
    t.w.set_fullscreen_kind(WindowMode::Exclusive);
    t.send(WM_SYSKEYDOWN, VK_RETURN, alt);
    check(t.w.mode() == WindowMode::Exclusive, "vollbild_exklusiv: Alt+Enter wählt exklusiv");
    t.send(WM_SYSKEYDOWN, VK_RETURN, alt);
    check(t.w.mode() == WindowMode::Windowed, "und zurück ins Fenster");
}

// Karte 4083: exklusiv zuerst im eingestellten Modus, ohne passenden Modus wie bisher das größte Vielfache.
SILVER_TEST(display_exclusive_size) {
    background_on();
    TestWindow t;
    t.w.set_exclusive_size(1024, 768);
    t.w.set_mode(WindowMode::Exclusive);
    check(
        t.w.exclusive_width() == 1024 && t.w.exclusive_height() == 768,
        "eingestellter Modus: " + std::to_string(t.w.exclusive_width()) + "x" + std::to_string(t.w.exclusive_height()));
    t.w.set_mode(WindowMode::Windowed);
    t.w.set_exclusive_size(641, 483);  // diesen Modus gibt es nicht
    t.w.set_mode(WindowMode::Exclusive);
    check(t.w.exclusive_width() % 640 == 0 && t.w.exclusive_width() > 0,
          "unbekannter Modus: k-fach, " + std::to_string(t.w.exclusive_width()));
}

// 5. Mausfang als Entscheidung: erst nach Klick, frei bei WA_INACTIVE, WM_KILLFOCUS, WM_ENTERSIZEMOVE, Minimieren und
//    im Menü; Rechteck in der Zeichenfläche; im Vollbild sofort; ClipCursor bleibt im Test unverändert.
SILVER_TEST(display_mouse_capture) {
    background_on();
    TestWindow t;
    RECT r = {};
    check(!t.clip(r), "Fenster: vor dem ersten Klick frei (Titelleiste bleibt greifbar)");
    t.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
    t.send(WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
    const bool caught = t.clip(r);
    const RECT pr = t.w.planned_rect();
    check(caught, "Klick ins Bild: gefangen");
    check(caught && r.left >= pr.left && r.top >= pr.top && r.right <= pr.right && r.bottom <= pr.bottom &&
              r.right - r.left == 640 && r.bottom - r.top == 480,
          "Rechteck = Bild 640x480 innerhalb des Fensters (" + str(r) + " in " + str(pr) + ")");
    t.send(WM_ACTIVATE, WA_INACTIVE, 0);
    check(!t.clip(r), "WA_INACTIVE (Alt-Tab): frei");
    t.send(WM_ACTIVATE, WA_ACTIVE, 0);
    check(!t.clip(r), "zurück im Fenster: frei bis zum nächsten Klick");
    t.send(WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(10, 10));
    t.send(WM_RBUTTONUP, 0, MAKELPARAM(10, 10));
    check(t.clip(r), "Rechtsklick fängt auch");
    t.send(WM_KILLFOCUS, 0, 0);
    check(!t.clip(r), "WM_KILLFOCUS: frei");
    t.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
    t.send(WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
    t.send(WM_ENTERSIZEMOVE, 0, 0);
    t.send(WM_EXITSIZEMOVE, 0, 0);
    check(!t.clip(r), "WM_ENTERSIZEMOVE (Fenster ziehen): frei");
    t.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
    t.send(WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
    t.want = false;
    check(!t.clip(r), "Menü (kein Spielzustand): frei");
    t.want = true;
    check(t.clip(r), "zurück im Spiel: wieder gefangen");
    // Nie ClipCursor im Test: die echte Begrenzung ist nicht das vorgemerkte Rechteck des Fensters (640x480, nie der
    // ganze Schirm). Ein Vorher-Nachher-Vergleich taugt nicht, andere Programme setzen ClipCursor selbst; randlos
    // taugt nicht, dort kann das Bild den ganzen Schirm füllen (GitHub-Runner 1024x768).
    RECT cur = {};
    GetClipCursor(&cur);
    check(!same(cur, r), "im Test nie ClipCursor: Begrenzung ist nicht unser Rechteck (" + str(cur) + ")");
    t.send(WM_SIZE, SIZE_MINIMIZED, 0);
    check(!t.clip(r), "minimiert: frei");

    t.w.set_mode(WindowMode::Borderless);
    t.send(WM_ACTIVATE, WA_ACTIVE, 0);
    const ViewRect v = fit_view(640, 480, t.w.width(), t.w.height(), true);
    const RECT mon = monitor_of(t.w.handle());
    const RECT want = {mon.left + (v.x > 0 ? v.x : 0), mon.top + (v.y > 0 ? v.y : 0),
                       mon.left + (v.x + v.w < t.w.width() ? v.x + v.w : t.w.width()),
                       mon.top + (v.y + v.h < t.w.height() ? v.y + v.h : t.w.height())};
    const bool full = t.clip(r);
    check(full && same(r, want), "randlos: sofort gefangen, Rechteck = sichtbares Bild (" + str(r) + ")");
    t.w.set_mode(WindowMode::Windowed);
}

// 6. Ränder als Pixelproben bei gebrochenem Faktor: 640x480 rot auf 1280x720 (1,5x, Bild 960x720 ab x = 160).
SILVER_TEST(display_borders) {
    Surface s(640, 480);
    s.clear(rgb(192, 0, 0));
    std::vector<uint32_t> scratch;
    for (int blur = 0; blur < 2; ++blur) {
        const int w = 1280, h = 720;
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp || !bits) {
            check(false, "Speicher-DC anlegen");
            DeleteDC(dc);
            return;
        }
        HGDIOBJ old = SelectObject(dc, bmp);
        re::win32::draw_picture(dc, {s.pixels(), s.width(), s.height()}, {w, h, true, blur != 0}, nullptr, scratch);
        GdiFlush();
        const uint32_t* px = static_cast<const uint32_t*>(bits);
        auto at = [&](int x, int y) { return px[y * w + x] & 0xffffff; };
        const std::string m = blur ? "unscharf" : "schwarz";
        check(at(640, 360) == rgb(192, 0, 0), m + ": Bildmitte unverändert");
        check(at(160, 360) == rgb(192, 0, 0) && at(1119, 360) == rgb(192, 0, 0), m + ": Bild von x = 160 bis 1119");
        if (blur)
            check(at(20, 360) != 0 && ((at(20, 360) >> 16) & 0xff) < 192 && (at(20, 360) & 0xffff) == 0,
                  "unscharf: Rand rot getönt und dunkler als der Inhalt");
        else
            check(at(20, 360) == 0 && at(159, 360) == 0 && at(1120, 360) == 0,
                  "schwarz: Rand bis zur Bildkante schwarz");
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
    }
}

// 7. Eingaben: Taste, Fokusverlust löscht alle Tasten (auch Alt, sonst hängt Alt nach Alt-Tab), Maustasten.
SILVER_TEST(display_input) {
    background_on();
    TestWindow t;
    t.send(WM_KEYDOWN, 'W', 0);
    check(t.w.key_down('W'), "W gedrückt");
    t.send(WM_SYSKEYDOWN, VK_MENU, LPARAM(1) << 29);
    check(t.w.key_down(VK_MENU), "Alt gedrückt");
    t.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(5, 5));
    check(t.w.mouse_left(), "linke Taste gedrückt");
    t.send(WM_KILLFOCUS, 0, 0);
    check(!t.w.key_down('W') && !t.w.key_down(VK_MENU) && !t.w.mouse_left(), "Fokusverlust: alle Tasten los");
}

// 10. Hintergrundmodus: Fenster nie im Vordergrund, Vordergrund unverändert, offscreen und nicht minimiert.
SILVER_TEST(display_background_never_foreground) {
    background_on();
    // Vordergrund gehört nie diesem Prozess. (Gleichheit mit vorher taugt nicht: wer am Rechner arbeitet, wechselt.)
    auto foreign = []() {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return pid != GetCurrentProcessId();
    };
    Window w("re-silver test", 320, 240);
    check(!MonitorFromWindow(w.handle(), MONITOR_DEFAULTTONULL), "Testfenster liegt außerhalb aller Bildschirme");
    bool never = foreign();
    for (int i = 0; i < 10; ++i) {
        w.pump_messages();
        Sleep(20);
        never = never && foreign();
    }
    check(never, "Vordergrund nie bei diesem Prozess (10 Proben)");
    check(IsIconic(w.handle()) == FALSE, "Fenster ist nicht minimiert");
}

// Karte 3749: Ein Klick auf das Taskleistensymbol (SC_RESTORE) holt das Hintergrundfenster auf den Hauptbildschirm,
// ohne den Vordergrund zu nehmen; Schließen schickt es zurück, ohne den Lauf zu beenden.
SILVER_TEST(display_background_reveal) {
    background_on();
    Window w("re-silver test", 320, 240);
    check(!IsIconic(w.handle()) && !MonitorFromWindow(w.handle(), MONITOR_DEFAULTTONULL),
          "Start: nicht minimiert, außerhalb");
    SendMessageA(w.handle(), WM_SYSCOMMAND, SC_RESTORE, 0);
    RECT r = {};
    GetWindowRect(w.handle(), &r);
    check(!IsIconic(w.handle()) && MonitorFromWindow(w.handle(), MONITOR_DEFAULTTONULL),
          "Taskleistenklick: sichtbar auf einem Bildschirm, Lage " + str(r));
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    check(pid != GetCurrentProcessId(), "ohne den Vordergrund zu nehmen");
    SendMessageA(w.handle(), WM_CLOSE, 0, 0);
    check(w.pump_messages(), "Schließen beendet den Lauf nicht");
    GetWindowRect(w.handle(), &r);
    check(!IsIconic(w.handle()) && !MonitorFromWindow(w.handle(), MONITOR_DEFAULTTONULL),
          std::string("Schließen: wieder außerhalb, minimiert ") + (IsIconic(w.handle()) ? "ja" : "nein") + ", Lage " +
              str(r));
    SendMessageA(w.handle(), WM_CLOSE, 0, 0);
    check(!w.pump_messages(), "ohne Aufruf beendet Schließen den Lauf wie vorher");
}

// 11. Schaufenster (silver.exe -showcase-window): Außenmaß genau die Kachel, versteckt ohne Fokus, nicht dauerhaft
// oben, kein Vollbild durch Alt+Enter, Maus nie eingefangen.
SILVER_TEST(display_showcase_tile) {
    background_on();
    const RECT tile = {37, 59, 37 + 713, 59 + 511};
    Window w("re-silver test", 640, 480, &tile);
    w.set_content_size(640, 480);
    w.pump_messages();
    RECT outer = {}, client = {}, frame = {0, 0, 0, 0};
    GetWindowRect(w.handle(), &outer);
    check(same(outer, tile), "Außenmaß " + str(outer) + ", Kachel " + str(tile));
    GetClientRect(w.handle(), &client);
    check(w.width() == client.right && w.height() == client.bottom && client.right > 600 && client.right < 713,
          "Client-Fläche " + str(client) + " für das Bild");
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    check(!IsWindowVisible(w.handle()) && pid != GetCurrentProcessId(), "im Hintergrundmodus unsichtbar, ohne Fokus");
    check(!(GetWindowLongA(w.handle(), GWL_EXSTYLE) & WS_EX_TOPMOST), "nicht dauerhaft oben");
    SendMessageA(w.handle(), WM_ACTIVATE, WA_ACTIVE, 0);
    SendMessageA(w.handle(), WM_SYSKEYDOWN, VK_RETURN, LPARAM(1) << 29);
    check(w.mode() == WindowMode::Windowed && !w.take_mode_changed() && same(w.planned_rect(), tile),
          "Alt+Enter wirkt nicht");
    SendMessageA(w.handle(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(100, 100));
    w.set_mouse_confined(true);
    RECT clip = {};
    check(!w.clip_rect(clip) && GetCapture() != w.handle(), "Maus wird nie eingefangen");
}
