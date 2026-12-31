// Anzeige (docs/module-anzeige.md): ganzzahlige Vergrößerung mit der 10-%-Regel (gleiche Zahlen wie re-sacredgold),
// Einpassen, unscharfe Ränder und die Ausgabe in einen Speicher-DC ohne Fenster.
#include "platform/os.h"

#ifdef _WIN32
#include "gdi_picture.h"
#else
#include <SDL.h>
#endif

#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "game/settings.h"
#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/window.h"

using namespace silver;
using silver::test::check;

namespace {

constexpr bool kInteger = true;  // whole factors, as the game shows the picture by default

bool is(const ViewRect& r, int x, int y, int w, int h) {
    return r.x == x && r.y == y && r.w == w && r.h == h;
}

std::string str(const ViewRect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

}  // namespace

SILVER_TEST(viewport_fit) {
    ViewRect r = fit_view(640, 480, 1920, 1080, true);
    check(is(r, 320, 60, 1280, 960), "1920x1080 ganzzahlig: 2x mittig (" + str(r) + ")");
    r = fit_view(640, 480, 1600, 900, true);
    check(is(r, 160, -30, 1280, 960), "1600x900: 1,875 aufgerundet auf 2x, 60 Zeilen beschnitten (" + str(r) + ")");
    r = fit_view(640, 480, 1366, 768, true);
    check(is(r, 171, 0, 1024, 768),
          "1366x768: 2x stünde 25 % über, 1x wäre 37 % kleiner, also eingepasst (" + str(r) + ")");
    r = fit_view(640, 480, 1280, 800, true);
    check(is(r, 106, 0, 1067, 800),
          "1280x800: 2x stünde 20 % über, 1x wäre 40 % kleiner, also eingepasst (" + str(r) + ")");
    r = fit_view(640, 480, 1920, 1200, true);
    check(is(r, 320, 120, 1280, 960), "1920x1200: 2,5 abgerundet auf 2x, nur 20 % kleiner (" + str(r) + ")");
    r = fit_view(640, 480, 3840, 2160, true);
    check(is(r, 640, 120, 2560, 1920), "3840x2160: 4,5 wird 4x, 5x stünde über (" + str(r) + ")");
    r = fit_view(640, 480, 2560, 1440, true);
    check(is(r, 320, 0, 1920, 1440), "2560x1440: genau 3x (" + str(r) + ")");
    r = fit_view(640, 480, 400, 300, true);
    check(is(r, 0, 0, 400, 300), "kleiner als 1x: eingepasst (" + str(r) + ")");
    r = fit_view(640, 480, 1920, 1080, false);
    check(is(r, 240, 0, 1440, 1080), "einpassen: 1440x1080 mit Rändern links und rechts (" + str(r) + ")");
    r = fit_view(640, 480, 0, 0, true);
    check(is(r, 0, 0, 0, 0), "leere Fläche: leeres Rechteck");
}

// Card 5598: a click goes through the centre of the window pixel. At a factor between 1 and 2 the plain division is one
// image pixel off in every third column, at whole factors both agree.
SILVER_TEST(viewport_mouse_pixel_centre) {
    const ViewRect r = fit_view(640, 480, 1280, 720, kInteger);
    check(is(r, 160, 0, 960, 720), "1280x720: factor 1.5 (" + str(r) + ")");
    int x = 0, y = 0;
    // Button from image pixel 100, 50: its first window pixel is 160 + 150, 75.
    window_to_image(r, 640, 480, 160 + 149, 74, x, y);
    check(x == 99 && y == 49, "outside the button edge: 99,49, got " + std::to_string(x) + "," + std::to_string(y));
    window_to_image(r, 640, 480, 160 + 150, 75, x, y);
    check(x == 100 && y == 50, "button edge: 100,50, got " + std::to_string(x) + "," + std::to_string(y));
    window_to_image(r, 640, 480, 160 + 151, 76, x, y);
    check(x == 101 && y == 51, "next window pixel shows 101,51, got " + std::to_string(x) + "," + std::to_string(y));
    window_to_image(r, 640, 480, 0, -5, x, y);
    check(x == 0 && y == 0, "left of and above the image: clamped to 0,0");
    window_to_image(r, 640, 480, 5000, 5000, x, y);
    check(x == 639 && y == 479, "beyond the image: clamped to 639,479");
    window_to_image(ViewRect{}, 640, 480, 10, 10, x, y);
    check(x == 0 && y == 0, "empty window: 0,0");

    // Every column of several window sizes against the sampling rule of the picture (centre of the window pixel).
    const int sizes[][2] = {{1280, 720}, {1280, 800}, {1366, 768}, {1028, 749}, {400, 300}, {1600, 900}, {1920, 1080}};
    for (const auto& s : sizes) {
        const ViewRect v = fit_view(640, 480, s[0], s[1], kInteger);
        int wrong = 0;
        for (int p = v.x; p < v.x + v.w; ++p) {
            window_to_image(v, 640, 480, p, 0, x, y);
            if (x != int((p - v.x + 0.5) * 640 / v.w)) ++wrong;
        }
        check(wrong == 0, std::to_string(s[0]) + "x" + std::to_string(s[1]) + ": " + std::to_string(wrong) +
                              " columns hit another pixel than the one shown");
    }
}

// The way there and back: the window pixel for an image pixel shows exactly this one, at every size the game uses.
SILVER_TEST(viewport_pointer_roundtrip) {
    const int sizes[][2] = {{640, 480}, {960, 720}, {1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {3840, 2160}};
    for (const auto& s : sizes)
        for (const int width : {640, 852}) {
            const ViewRect r = fit_view(width, 480, s[0], s[1], kInteger);
            if (r.w < width) continue;  // shown smaller: several image pixels share a window pixel
            int wrong = 0;
            for (int i = 0; i < width; ++i) {
                int px = 0, py = 0, x = 0, y = 0;
                image_to_window(r, width, 480, i, i % 480, px, py);
                window_to_image(r, width, 480, px, py, x, y);
                wrong += x != i || y != i % 480;
            }
            check(wrong == 0, std::to_string(s[0]) + "x" + std::to_string(s[1]) + ", image " + std::to_string(width) +
                                  ": " + std::to_string(wrong) + " pixels come back wrong");
        }
}

// Player report: wide screens (21:9 and 32:9), full screen and a maximized window, classic and widescreen view.
SILVER_TEST(report_wide_screen) {
    const game::Settings automatic = [] {
        game::Settings s;
        s.sharp = 0;
        return s;
    }();
    check(automatic.sharp_factor(1440) == 3 && automatic.sharp_factor(1369) == 3, "interface scale 3 at 1440 lines");
    // client width and height of the screen or of a maximized window on it
    const int sizes[][2] = {{3440, 1440}, {5120, 1440}, {3440, 1369}, {5120, 1369}};
    for (const auto& s : sizes)
        for (const int width : {640, 768, 854}) {
            const std::string n =
                std::to_string(s[0]) + "x" + std::to_string(s[1]) + ", image " + std::to_string(width) + ": ";
            const ViewRect r = fit_view(width, 480, s[0], s[1], kInteger);
            // A maximized window is 1369 high: 3x overshoots by 5 %, so the 10 % rule cuts 35 window rows each side.
            const int cut = (1440 - s[1]) / 2;
            check(is(r, (s[0] - width * 3) / 2, -cut, width * 3, 1440), n + "3x and centred (" + str(r) + ")");
            const int top = cut ? 11 : 0, bottom = cut ? 467 : 479;  // first and last image row the screen shows
            const auto hits = [&](int px, int py, int want_x, int want_y) {
                int x = 0, y = 0;
                window_to_image(r, width, 480, px, py, x, y);
                check(x == want_x && y == want_y,
                      n + "window " + std::to_string(px) + "," + std::to_string(py) + " hits " + std::to_string(x) +
                          "," + std::to_string(y) + ", want " + std::to_string(want_x) + "," + std::to_string(want_y));
            };
            // Corners of the picture and of the whole screen (the borders clamp to the picture).
            for (const bool screen : {false, true}) {
                const int left = screen ? 0 : r.x, right = screen ? s[0] - 1 : r.x + r.w - 1;
                hits(left, 0, 0, top);
                hits(right, 0, width - 1, top);
                hits(left, s[1] - 1, 0, bottom);
                hits(right, s[1] - 1, width - 1, bottom);
            }
        }
}

#ifndef _WIN32
// The same through the SDL window (Windows: display_mouse_pixel_centre). The dummy driver has no Retina factor and
// never opens a window.
SILVER_TEST(viewport_mouse_window) {
    const char* old = std::getenv("SDL_VIDEODRIVER");
    const std::string before = old ? old : "";
    ::setenv("SDL_VIDEODRIVER", "dummy", 1);
    {
        Window w("re-silver test", 960, 720);
        check(w.width() == 960 && w.height() == 720, "window 960x720, factor 1.5");
        const auto hit = [&w](int px, int py, int want_x, int want_y) {
            SDL_Event e = {};
            e.type = SDL_MOUSEMOTION;
            e.motion.x = px, e.motion.y = py;
            SDL_PushEvent(&e);
            w.pump_messages();
            int x = 0, y = 0;
            w.mouse_in(640, 480, x, y);
            check(x == want_x && y == want_y, "window " + std::to_string(px) + "," + std::to_string(py) + " hits " +
                                                  std::to_string(x) + "," + std::to_string(y));
        };
        hit(149, 74, 99, 49);
        hit(150, 75, 100, 50);
        hit(151, 76, 101, 51);
        w.set_mouse_in(640, 480, 100, 380);
        w.pump_messages();
        int x = 0, y = 0;
        w.mouse_in(640, 480, x, y);
        check(x == 100 && y == 380, "pointer set to 100,380, is " + std::to_string(x) + "," + std::to_string(y));
    }
    if (old)
        ::setenv("SDL_VIDEODRIVER", before.c_str(), 1);
    else
        ::unsetenv("SDL_VIDEODRIVER");
}
#endif

SILVER_TEST(viewport_present) {
    // Bild: links rot, rechts blau; Ausgabe 1600x900 ganzzahlig (2x, oben und unten 30 Zeilen beschnitten).
    Surface s(640, 480);
    s.fill_rect(0, 0, 320, 480, rgb(200, 0, 0));
    s.fill_rect(320, 0, 320, 480, rgb(0, 0, 200));
    std::vector<uint32_t> backdrop;
    make_backdrop(s.pixels(), 640, 480, 160, 90, backdrop);
    const uint32_t left = backdrop[45 * 160 + 2], right = backdrop[45 * 160 + 157];
    check(((left >> 16) & 0xff) > 40 && ((left >> 16) & 0xff) < 100 && (left & 0xff) == 0,
          "Randbild links dunkelrot (" + std::to_string((left >> 16) & 0xff) + ")");
    check((right & 0xff) > 40 && ((right >> 16) & 0xff) == 0, "Randbild rechts dunkelblau");

#ifdef _WIN32
    for (int blur = 0; blur < 2; ++blur) {
        const int w = 1600, h = 900;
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
        std::fill(static_cast<uint32_t*>(bits), static_cast<uint32_t*>(bits) + w * h, 0x00ff00ffu);  // Magenta
        re::win32::draw_picture(dc, {s.pixels(), s.width(), s.height()}, {w, h, true, blur != 0}, nullptr, backdrop);
        GdiFlush();
        const uint32_t* px = static_cast<const uint32_t*>(bits);
        auto at = [&](int x, int y) { return px[y * w + x] & 0xffffff; };
        const std::string mode = blur ? "unscharf" : "schwarz";
        check(at(400, 450) == rgb(200, 0, 0) && at(1200, 450) == rgb(0, 0, 200), mode + ": Bild 2x mittig");
        check(at(159, 450) != 0xff00ff && at(1441, 450) != 0xff00ff, mode + ": Ränder links und rechts gefüllt");
        if (blur)
            check(at(20, 450) != 0 && ((at(20, 450) >> 16) & 0xff) < 200, "unscharf: Rand links dunkler Rotton");
        else
            check(at(20, 450) == 0 && at(1580, 450) == 0, "schwarz: Ränder schwarz");
        // Bild beginnt bei x=160: Spalte 160 gehört schon zum Bild, 159 zum Rand.
        check(at(160, 450) == rgb(200, 0, 0), mode + ": Bildkante bei x=160");
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
    }
#endif
}
