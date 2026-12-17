// Direct3D-9-Anzeige (engine/platform/present_d3d9_win32.h): Gerät auf einem unsichtbaren Hilfsfenster, ein Bild mit
// Punktabtastung zeigen, die Zeichenfläche zurücklesen. Gibt es kein Gerät (CI-Runner ohne Grafikkarte, gesperrter
// Bildschirm), meldet der Fall das und gilt als bestanden: dann bleibt es im Spiel bei GDI. Filter: present_d3d9
#ifdef _WIN32
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <functional>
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

constexpr bool kPoint = false;  // present(): Punktabtastung
constexpr bool kPlain = false;  // present_surface(): ohne ganzzahlige Skalierung, ohne unscharfe Ränder
constexpr uint32_t kRed = 0xFF0000, kGreen = 0x00FF00, kBlue = 0x0000FF, kYellow = 0xFFFF00;

HWND hidden_window(int w, int h) {
    // Nie gezeigt: ein Popup außerhalb des Bildschirms genügt als Ziel für das Gerät.
    return CreateWindowExA(0, "STATIC", "", WS_POPUP, -32000, -32000, w, h, nullptr, nullptr, GetModuleHandleA(nullptr),
                           nullptr);
}

uint32_t px(const Surface& s, int x, int y) {
    return s.pixels()[static_cast<size_t>(y) * static_cast<size_t>(s.width()) + static_cast<size_t>(x)] & 0xFFFFFF;
}

// Vier Felder (je 8x8 Pixel) mit eigener Farbe.
Surface four_fields() {
    Surface src(16, 16);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            src.pixels()[y * 16 + x] = y < 8 ? (x < 8 ? kRed : kGreen) : (x < 8 ? kBlue : kYellow);
    return src;
}

ViewRect rect(int x, int y, int w, int h) {
    ViewRect r;
    r.x = x, r.y = y, r.w = w, r.h = h;
    return r;
}

int first_edge_x(const Surface& s, int y, int from, int to) {
    for (int x = from; x < to; ++x)
        if (px(s, x, y) != px(s, x - 1, y)) return x;
    return -1;
}

int first_edge_y(const Surface& s, int x, int from, int to) {
    for (int y = from; y < to; ++y)
        if (px(s, x, y) != px(s, x, y - 1)) return y;
    return -1;
}

// 16x16 auf 80x40 in der Mitte eines 160x100 Fensters: vier Farben, schwarze Ränder.
void check_centered(D3d9Presenter& p, const Surface& src) {
    if (!p.present(src, rect(40, 30, 80, 40), SIZE{160, 100}, kPoint)) return;
    Surface back(1, 1);
    check(p.read_back(back) && back.width() == 160 && back.height() == 100, "Zeichenfläche folgt der Fenstergröße");
    if (back.width() != 160 || back.height() != 100) return;
    check(px(back, 41, 31) == kRed && px(back, 118, 31) == kGreen && px(back, 41, 68) == kBlue &&
              px(back, 118, 68) == kYellow,
          "Punktabtastung: jedes Feld eine Farbe, ohne Mischung");
    // Die Karte darf die Kante um bis zu ein halbes Quellpixel (hier 2,5 Pixel) verschieben (gemessen: 2 und 1).
    const int ex = first_edge_x(back, 40, 41, 120), ey = first_edge_y(back, 60, 31, 70);
    check(ex >= 77 && ex <= 83 && ey >= 48 && ey <= 53,
          "Feldgrenzen in der Mitte (x " + std::to_string(ex) + ", y " + std::to_string(ey) + ")");
    check(px(back, 5, 5) == 0 && px(back, 155, 95) == 0 && px(back, 39, 50) == 0 && px(back, 120, 50) == 0,
          "Ränder schwarz");
}

// Ganzzahlig vergrößert ragt das Bild über den Rand (x, y negativ): der Teil im Fenster stimmt weiter.
void check_cropped(D3d9Presenter& p, const Surface& src) {
    const bool shown = p.present(src, rect(-20, -10, 200, 120), SIZE{160, 100}, kPoint);
    check(shown, "über den Rand ragendes Rechteck wird gekürzt gezeigt");
    Surface back(1, 1);
    if (!shown || !p.read_back(back) || back.width() != 160 || back.height() != 100) return;
    check(px(back, 0, 0) == kRed && px(back, 159, 0) == kGreen && px(back, 0, 99) == kBlue &&
              px(back, 159, 99) == kYellow,
          "gekürztes Ziel: Quellausschnitt im selben Verhältnis");
}

void check_resize(D3d9Presenter& p, HWND hwnd, const Surface& src) {
    SetWindowPos(hwnd, nullptr, 0, 0, 200, 120, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    Surface back(1, 1);
    if (p.present(src, rect(0, 0, 200, 120), SIZE{200, 120}, kPoint) && p.read_back(back))
        check(back.width() == 200 && back.height() == 120, "nach Größenänderung 200x120");
}

double average_ms(int n, const std::function<void()>& frame) {
    using Clock = std::chrono::steady_clock;
    frame();  // warm
    const Clock::time_point t0 = Clock::now();
    for (int i = 0; i < n; ++i) frame();
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
}

}  // namespace

SILVER_TEST(present_d3d9) {
    HWND hwnd = hidden_window(160, 100);
    check(hwnd != nullptr, "Hilfsfenster");
    if (!hwnd) return;
    std::string why;
    std::unique_ptr<D3d9Presenter> p = D3d9Presenter::create(hwnd, why);
    if (p) {
        const Surface src = four_fields();
        check_centered(*p, src);
        check_cropped(*p, src);
        check_resize(*p, hwnd, src);
        check(!p->failed(), "nach den Fällen nicht dauerhaft kaputt: " + p->error());
    } else {
        check(!why.empty(), "kein Direct3D-9-Gerät, Grund genannt, es bleibt bei GDI: " + why);
    }
    p.reset();
    DestroyWindow(hwnd);
}

// Messung, kein Urteil: was die Ausgabe eines 3416x1920-Bilds (16:9 bei Faktor 4) in ein 3840x2160-Fenster kostet,
// GDI (StretchDIBits) gegen Direct3D 9 (Hochladen und StretchRect). Die Zahlen stehen im Namen der Prüfung.
SILVER_TEST(present_d3d9_timing) {
    const int sw = 3416, sh = 1920, dw = 3840, dh = 2160, n = 20;
    Surface src(sw, sh);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
            src.pixels()[static_cast<size_t>(y) * sw + x] = uint32_t(x * 7 + y * 13) & 0xFFFFFF;
    // GDI: in ein Speicherbild derselben Größe wie das Fenster
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, dw, dh);
    ReleaseDC(nullptr, screen);
    double gdi_ms = -1;
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        std::vector<uint32_t> scratch;
        gdi_ms = average_ms(n, [&] { present_surface(mem, dw, dh, src, kPlain, kPlain, scratch); });
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    double d3d_ms = -1;
    HWND hwnd = hidden_window(dw, dh);
    std::string why;
    std::unique_ptr<D3d9Presenter> p = hwnd ? D3d9Presenter::create(hwnd, why) : nullptr;
    const ViewRect r = fit_view(sw, sh, dw, dh, kPlain);
    if (p && p->present(src, r, SIZE{dw, dh}, kPoint))
        d3d_ms = average_ms(n, [&] { p->present(src, r, SIZE{dw, dh}, kPoint); });
    p.reset();
    if (hwnd) DestroyWindow(hwnd);
    char line[200];
    std::snprintf(line, sizeof(line),
                  "Ausgabe 3416x1920 nach 3840x2160: GDI %.1f ms, Direct3D 9 %.1f ms (negativ: nicht messbar)", gdi_ms,
                  d3d_ms);
    check(true, line);
}
#endif
