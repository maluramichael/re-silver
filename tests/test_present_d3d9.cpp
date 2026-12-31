// Direct3D 9 integration tests on hidden windows. The reference comes from Anvil's GDI presenter in a memory DC.
#ifdef _WIN32
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "check.h"
#include "d3d9_calls.h"
#include "gdi_picture.h"
#include "gfx/surface.h"
#include "platform/window.h"
#include "re/perf.h"

using namespace silver;
using re::win32::D3d9Presenter;
using silver::test::check;

namespace {

constexpr bool kWholeSteps = true;
constexpr bool kPoint = false;    // present(): Punktabtastung
constexpr bool kDirect3d = true;  // set_output()
constexpr bool kGdi = false;
constexpr bool kPlain = false;
constexpr uint32_t kRed = 0xFF0000, kGreen = 0x00FF00, kBlue = 0x0000FF, kYellow = 0xFFFF00;

HWND hidden_window(int w, int h) {
    // Nie gezeigt: ein Popup außerhalb des Bildschirms genügt als Ziel für das Gerät.
    return CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "STATIC", "", WS_POPUP, -32000, -32000, w, h, nullptr,
                           nullptr, GetModuleHandleA(nullptr), nullptr);
}

// Für RE_TEST_NEEDS: nullptr, wenn sich ein Gerät anlegen lässt, sonst der Grund (als "Pfad", den es nicht gibt, so
// zählt der Testrahmen den Fall als übersprungen). Läuft einmal beim Anmelden der Fälle.
const char* d3d9_missing() {
    static const std::string reason = [] {
        HWND hwnd = hidden_window(16, 16);
        const bool made = hwnd && D3d9Presenter(hwnd, {false}).ok();
        if (hwnd) DestroyWindow(hwnd);
        return made ? std::string() : "no Direct3D 9 device";
    }();
    return reason.empty() ? nullptr : reason.c_str();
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

double average_ms(int n, const std::function<void()>& frame) {
    using Clock = std::chrono::steady_clock;
    frame();  // warm
    const Clock::time_point t0 = Clock::now();
    for (int i = 0; i < n; ++i) frame();
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
}

// The GDI fallback in an off-screen memory picture of the client size.
Surface gdi_picture(const Surface& src, int w, int h) {
    Surface out(w, h);
    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        std::vector<uint32_t> scratch;
        re::win32::draw_picture(mem, {src.pixels(), src.width(), src.height()}, {w, h, kWholeSteps, kPlain}, nullptr,
                                scratch);
        GdiFlush();
        std::memcpy(out.pixels(), bits, static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    return out;
}

// Pixel, in denen sich die gleich großen Bilder unterscheiden.
int differences(const Surface& a, const Surface& b) {
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) n += px(a, x, y) != px(b, x, y) ? 1 : 0;
    return n;
}

}  // namespace

RE_TEST_NEEDS(present_d3d9, d3d9_missing()) {
    Window w("present_d3d9_resize", 320, 240);
    w.set_presentation(kWholeSteps, kPlain);
    w.set_output(kDirect3d, kPoint);
    const Surface src = four_fields();
    w.present(src);
    Surface got(1, 1);
    check(w.read_presented(got) && got.width() == 320 && got.height() == 240, "initial Direct3D client size");

    RECT outer = {};
    GetWindowRect(w.handle(), &outer);
    SetWindowPos(w.handle(), nullptr, 0, 0, outer.right - outer.left + 40, outer.bottom - outer.top + 20,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    w.present(src);
    check(w.read_presented(got) && got.width() == 360 && got.height() == 260, "readback follows client resize");
    if (got.width() == 360 && got.height() == 260)
        check(differences(got, gdi_picture(src, 360, 260)) == 0, "resized picture agrees with GDI");

    w.set_output(kGdi, kPoint);
    w.present(src);
    check(w.output_info() == "GDI" && !w.read_presented(got), "switching to GDI invalidates Direct3D readback");
    w.set_output(kDirect3d, kPoint);
    w.present(src);
    check(w.read_presented(got), "switching back creates a working Direct3D device");

    w.set_mode(WindowMode::Borderless);
    w.present(src);
    check(w.read_presented(got) && got.width() == w.width() && got.height() == w.height(),
          "hidden borderless readback has the planned client size");
    w.set_mode(WindowMode::Windowed);
    w.present(src);
    check(w.read_presented(got) && got.width() == 320 && got.height() == 240,
          "switching back restores the original window size");
}

SILVER_TEST(present_d3d9_fallback) {
    using re::win32::exchange_d3d9_calls;
    struct RestoreCalls {
        const re::win32::D3d9Calls before =
            exchange_d3d9_calls({[]() -> IDirect3D9* { return nullptr; }, nullptr, nullptr});
        RestoreCalls() = default;
        ~RestoreCalls() { exchange_d3d9_calls(before); }
        RestoreCalls(const RestoreCalls&) = delete;
        RestoreCalls& operator=(const RestoreCalls&) = delete;
        RestoreCalls(RestoreCalls&&) = delete;
        RestoreCalls& operator=(RestoreCalls&&) = delete;
    };
    const RestoreCalls restore;
    Window w("present_d3d9_fallback", 160, 100);
    w.set_output(kDirect3d, kPoint);
    w.present(four_fields());
    Surface got(1, 1);
    check(w.output_info() == "GDI (Direct3D 9 unavailable)" && !w.read_presented(got),
          "a missing Direct3D device selects GDI without a stale readback");
}

// Der ganze Weg der Ausgabe im Hintergrundmodus (darin läuft der Testlauf): Window ohne sichtbares Fenster, Direct3D 9
// gegen GDI. 160x100 mit eigener Farbe je Pixel, ganzzahlig 4x in 660x420, also rundum 10 Pixel Rand.
RE_TEST_NEEDS(present_d3d9_window, d3d9_missing()) {
    check(background_mode(), "Testlauf im Hintergrundmodus");
    Surface src(160, 100);
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
            src.pixels()[y * src.width() + x] = uint32_t(x + 1) << 16 | uint32_t(y + 1) << 8 | 0x55;
    Window w("present_d3d9_window", 660, 420);
    w.set_presentation(kWholeSteps, kPlain);
    w.set_output(kDirect3d, kPoint);
    w.present(src);
    Surface got(1, 1);
    const bool read = w.read_presented(got);
    check(read, "Bild über Direct3D 9 gezeigt und zurückgelesen, Ausgabe: " + w.output_info());
    if (!read) return;
    const Surface want = gdi_picture(src, 660, 420);
    check(got.width() == 660 && got.height() == 420, "gezeigtes Bild hat die Fenstergröße");
    if (got.width() != 660 || got.height() != 420) return;
    const int off = differences(got, want);
    check(off == 0, "Direct3D 9 zeigt Pixel für Pixel dasselbe wie GDI, abweichend: " + std::to_string(off));
    check(px(got, 0, 0) == 0 && px(got, 330, 210) != 0, "Rand schwarz, Mitte Bild");
}

// The performance display over Direct3D 9: the panel is where GDI draws it, with the same colours up to the rounding of
// the blend, and without it the picture is again exactly the old one.
RE_TEST_NEEDS(present_d3d9_overlay, d3d9_missing()) {
    Surface src(160, 100);
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
            src.pixels()[y * src.width() + x] = uint32_t(x + 1) << 16 | uint32_t(y + 1) << 8 | 0x55;
    re::perf::Display perf;
    perf.set_level(re::perf::Level::Detailed);
    for (int i = 0; i <= 120; ++i) perf.frame(i / 60.0);
    Window w("present_d3d9_overlay", 660, 420);
    w.set_presentation(kWholeSteps, kPlain);
    w.set_output(kDirect3d, kPoint);
    w.set_overlay(&perf);
    w.present(src);
    Surface got(1, 1);
    const re::perf::Image* panel = perf.image(660, 420);
    check(panel && w.read_presented(got) && got.width() == 660 && got.height() == 420,
          "shown over Direct3D 9: " + w.output_info());
    if (!panel || got.width() != 660 || got.height() != 420) return;
    Surface want = gdi_picture(src, 660, 420);
    re::perf::blend(*panel, want.pixels(), 660, 420, 660);
    int far_off = 0;
    for (int y = 0; y < 420; ++y)
        for (int x = 0; x < 660; ++x) {
            const uint32_t a = px(got, x, y), b = px(want, x, y);
            for (int shift = 0; shift < 24; shift += 8)
                if (std::abs(int((a >> shift) & 0xFF) - int((b >> shift) & 0xFF)) > 2) ++far_off;
        }
    check(far_off == 0, "panel as blended in software, channels off by more than 2: " + std::to_string(far_off));
    w.set_overlay(nullptr);
    w.present(src);
    check(w.read_presented(got) && differences(got, gdi_picture(src, 660, 420)) == 0,
          "without the display the picture is exactly the old one");
}

// Messung, kein Urteil: was die Ausgabe eines 3416x1920-Bilds (16:9 bei Faktor 4) in ein 3840x2160-Fenster kostet,
// GDI (StretchDIBits) gegen Direct3D 9 (Hochladen und Zeichnen). Die Zahlen stehen im Namen der Prüfung.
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
        gdi_ms = average_ms(n, [&] {
            re::win32::draw_picture(mem, {src.pixels(), sw, sh}, {dw, dh, kPlain, kPlain}, nullptr, scratch);
        });
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    double d3d_ms = -1;
    HWND hwnd = hidden_window(dw, dh);
    if (hwnd) {
        {
            D3d9Presenter p(hwnd, {false});
            if (p.present(src.pixels(), sw, sh)) d3d_ms = average_ms(n, [&] { p.present(src.pixels(), sw, sh); });
        }
        DestroyWindow(hwnd);
    }
    char line[200];
    std::snprintf(line, sizeof(line),
                  "Ausgabe 3416x1920 nach 3840x2160: GDI %.1f ms, Direct3D 9 %.1f ms (negativ: nicht messbar)", gdi_ms,
                  d3d_ms);
    check(true, line);
}
#endif
