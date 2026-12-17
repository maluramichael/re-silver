// Direct3D-9-Anzeige (engine/platform/present_d3d9_win32.h): Gerät auf einem unsichtbaren Hilfsfenster, ein Bild mit
// Punktabtastung zeigen, die Zeichenfläche zurücklesen. Gibt es kein Gerät (CI-Runner ohne Grafikkarte, gesperrter
// Bildschirm), meldet der Fall das und gilt als bestanden: dann bleibt es im Spiel bei GDI. Filter: present_d3d9
#ifdef _WIN32
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/present_d3d9_win32.h"
#include "platform/window.h"

using namespace silver;
using silver::test::check;

namespace {

HWND hidden_window(int w, int h) {
    // Nie gezeigt: ein Popup außerhalb des Bildschirms genügt als Ziel für das Gerät.
    return CreateWindowExA(0, "STATIC", "", WS_POPUP, -32000, -32000, w, h, nullptr, nullptr, GetModuleHandleA(nullptr),
                           nullptr);
}

uint32_t px(const Surface& s, int x, int y) {
    return s.pixels()[static_cast<size_t>(y) * static_cast<size_t>(s.width()) + static_cast<size_t>(x)] & 0xFFFFFF;
}

}  // namespace

SILVER_TEST(present_d3d9) {
    const int cw = 160, ch = 100;
    HWND hwnd = hidden_window(cw, ch);
    check(hwnd != nullptr, "Hilfsfenster");
    if (!hwnd) return;
    std::string why;
    std::unique_ptr<D3d9Presenter> p = D3d9Presenter::create(hwnd, why);
    if (!p) {
        check(!why.empty(), "kein Direct3D-9-Gerät, Grund genannt, es bleibt bei GDI: " + why);
        DestroyWindow(hwnd);
        return;
    }
    // Vier Felder (je 8x8 Pixel) mit eigener Farbe, auf 80x40 in der Mitte gestreckt, Rest schwarz.
    Surface src(16, 16);
    const uint32_t c00 = 0xFF0000, c10 = 0x00FF00, c01 = 0x0000FF, c11 = 0xFFFF00;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) src.pixels()[y * 16 + x] = y < 8 ? (x < 8 ? c00 : c10) : (x < 8 ? c01 : c11);
    ViewRect r;
    r.x = 40, r.y = 30, r.w = 80, r.h = 40;
    const bool shown = p->present(src, r, cw, ch, false);
    check(shown || !p->failed(), "Bild gezeigt oder gerade nicht möglich, nicht dauerhaft kaputt: " + p->error());
    if (!shown) {
        DestroyWindow(hwnd);
        return;
    }
    Surface back(1, 1);
    check(p->read_back(back) && back.width() == cw && back.height() == ch, "Zeichenfläche folgt der Fenstergröße");
    if (back.width() == cw && back.height() == ch) {
        check(
            px(back, 41, 31) == c00 && px(back, 118, 31) == c10 && px(back, 41, 68) == c01 && px(back, 118, 68) == c11,
            "Punktabtastung: jedes Feld eine Farbe, ohne Mischung");
        // Die Karte darf die Kante um bis zu ein halbes Quellpixel (hier 2,5 Pixel) verschieben (gemessen: 2 und 1).
        int ex = -1, ey = -1;
        for (int x = 41; x < 120 && ex < 0; ++x)
            if (px(back, x, 40) != px(back, x - 1, 40)) ex = x;
        for (int y = 31; y < 70 && ey < 0; ++y)
            if (px(back, 60, y) != px(back, 60, y - 1)) ey = y;
        check(ex >= 77 && ex <= 83 && ey >= 48 && ey <= 53,
              "Feldgrenzen in der Mitte (x " + std::to_string(ex) + ", y " + std::to_string(ey) + ")");
        check(px(back, 5, 5) == 0 && px(back, 155, 95) == 0 && px(back, 39, 50) == 0 && px(back, 120, 50) == 0,
              "Ränder schwarz");
    }
    // Ganzzahlig vergrößert ragt das Bild über den Rand (x, y negativ): der Teil im Fenster stimmt weiter.
    r.x = -20, r.y = -10, r.w = 200, r.h = 120;  // 100 Pixel je Feld, Fenster zeigt den Ausschnitt 20..180 x 10..110
    const bool cropped = p->present(src, r, cw, ch, false);
    check(cropped, "über den Rand ragendes Rechteck wird gekürzt gezeigt");
    if (cropped && p->read_back(back) && back.width() == cw && back.height() == ch)
        check(px(back, 0, 0) == c00 && px(back, cw - 1, 0) == c10 && px(back, 0, ch - 1) == c01 &&
                  px(back, cw - 1, ch - 1) == c11,
              "gekürztes Ziel: Quellausschnitt im selben Verhältnis");
    // Größenänderung des Fensters: die Zeichenfläche folgt (Reset).
    SetWindowPos(hwnd, nullptr, 0, 0, 200, 120, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    r.x = 0, r.y = 0, r.w = 200, r.h = 120;
    if (p->present(src, r, 200, 120, false) && p->read_back(back))
        check(back.width() == 200 && back.height() == 120, "nach Größenänderung 200x120");
    DestroyWindow(hwnd);
}

// Messung, kein Urteil: was die Ausgabe eines 3416x1920-Bilds (16:9 bei Faktor 4) in ein 3840x2160-Fenster kostet,
// GDI (StretchDIBits) gegen Direct3D 9 (Hochladen und StretchRect). Die Zahlen stehen im Protokoll des Tests.
SILVER_TEST(present_d3d9_timing) {
    const int sw = 3416, sh = 1920, dw = 3840, dh = 2160, n = 20;
    Surface src(sw, sh);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
            src.pixels()[static_cast<size_t>(y) * sw + x] = uint32_t(x * 7 + y * 13) & 0xFFFFFF;
    const ViewRect r = fit_view(sw, sh, dw, dh, false);
    using Clock = std::chrono::steady_clock;
    // GDI: in ein Speicherbild derselben Größe wie das Fenster
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, dw, dh);
    ReleaseDC(nullptr, screen);
    double gdi_ms = -1;
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        std::vector<uint32_t> scratch;
        present_surface(mem, dw, dh, src, false, false, scratch);  // warm
        const Clock::time_point t0 = Clock::now();
        for (int i = 0; i < n; ++i) present_surface(mem, dw, dh, src, false, false, scratch);
        gdi_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    double d3d_ms = -1;
    HWND hwnd = hidden_window(dw, dh);
    std::string why;
    std::unique_ptr<D3d9Presenter> p = hwnd ? D3d9Presenter::create(hwnd, why) : nullptr;
    if (p && p->present(src, r, dw, dh, false)) {
        const Clock::time_point t0 = Clock::now();
        for (int i = 0; i < n; ++i) p->present(src, r, dw, dh, false);
        d3d_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
    }
    p.reset();
    if (hwnd) DestroyWindow(hwnd);
    char line[200];
    std::snprintf(line, sizeof(line),
                  "Ausgabe 3416x1920 nach 3840x2160: GDI %.1f ms, Direct3D 9 %.1f ms (negativ: nicht messbar)", gdi_ms,
                  d3d_ms);
    check(true, line);
}
#endif
