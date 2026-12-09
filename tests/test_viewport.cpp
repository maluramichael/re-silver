// Anzeige (docs/module-anzeige.md): ganzzahlige Vergrößerung mit der 10-%-Regel (gleiche Zahlen wie re-sacredgold),
// Einpassen, unscharfe Ränder und die Ausgabe in einen Speicher-DC ohne Fenster.
#include "platform/os.h"

#include <string>
#include <vector>

#include "check.h"
#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/window.h"

using namespace silver;
using silver::test::check;

namespace {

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

#ifdef _WIN32  // present_surface zeichnet per GDI in einen Speicher-DC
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
        present_surface(dc, w, h, s, true, blur != 0, backdrop);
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
