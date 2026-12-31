// Performance display (anvil re/perf.h, docs/module-anzeige.md): settings, the runs in which it stays off, the open F10
// menu after Ctrl+F11 and the GDI output into a memory DC. Direct3D 9: test_present_d3d9.cpp. Filter: performance_
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "game/internal_menu.h"
#include "game/settings.h"
#include "gfx/surface.h"
#include "re/perf.h"
#ifdef _WIN32
#include "gdi_picture.h"
#endif

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr bool kPlays = false, kTakesPictures = true;  // performance_display_allowed
constexpr bool kCtrl = true;                           // Display::key

// Two seconds at 60 frames per second on a made-up clock.
void run_frames(re::perf::Display& perf) {
    for (int i = 0; i <= 120; ++i) perf.frame(i / 60.0);
}

}  // namespace

SILVER_TEST(performance_display_settings) {
    const Settings def;
    check(def.performance_display == re::perf::Level::Off && def.performance_corner == re::perf::Corner::TopRight,
          "off by default, top right");
    const Settings s = parse_settings("performance_display=Detailed\r\nperformance_corner=bottom_left\r\n");
    check(s.performance_display == re::perf::Level::Detailed && s.performance_corner == re::perf::Corner::BottomLeft,
          "read from silver.ini");
    check(parse_settings(format_settings(s)) == s && s != def, "written to silver.ini and read back");
    std::vector<std::string> warnings;
    const Settings bad = parse_settings("performance_display=big\r\nperformance_corner=middle\r\n", &warnings);
    check(bad == def && warnings.size() == 2, "unknown values: the defaults and two warnings");
}

SILVER_TEST(performance_display_runs) {
    const MenuRun watched;
    check(performance_display_allowed(watched, kPlays), "a run somebody plays");
    check(!performance_display_allowed(watched, kTakesPictures), "not in a run that writes pictures (-shot)");
    MenuRun background, autopilot, bot, scripted, headless;
    background.background = true, autopilot.autopilot = true, bot.combat_bot = true;
    scripted.scripted = true, headless.headless = true;
    for (const MenuRun& run : {background, autopilot, bot, scripted, headless})
        check(!performance_display_allowed(run, kPlays), "not in test, autopilot, recording and headless runs");

    re::perf::Display perf;
    perf.set_level(re::perf::Level::Detailed);
    perf.set_allowed(false);
    run_frames(perf);
    check(perf.image(640, 480) == nullptr, "not allowed: nothing to draw");
    check(!perf.key(re::perf::kKey, kCtrl) && perf.level() == re::perf::Level::Detailed,
          "not allowed: Ctrl+F11 stays with the game");
}

SILVER_TEST(performance_display_menu_keeps_key_change) {
    InternalMenu menu;
    Settings settings;
    const MenuContext ctx;
    InputFrame open;
    open.ui.key_pressed[settings.menu_key] = true;
    menu.update(open, settings, ctx);
    settings.performance_display = re::perf::Level::Small;  // Ctrl+F11 in app/game_shell.cpp
    menu.refresh(settings);
    const InternalMenu::Result r = menu.update(InputFrame(), settings, ctx);
    check(menu.is_open() && !r.settings_changed && settings.performance_display == re::perf::Level::Small,
          "the open menu keeps the level chosen by the key");
}

#ifdef _WIN32
namespace {

constexpr bool kWholeSteps = true, kBlurredBorders = true;

// The Anvil GDI presenter into a memory picture of the window's size.
Surface gdi_window(const Surface& src, int w, int h, const re::perf::Image* overlay) {
    Surface out(w, h);
    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        std::vector<uint32_t> scratch;
        re::win32::draw_picture(mem, {src.pixels(), src.width(), src.height()}, {w, h, kWholeSteps, kBlurredBorders},
                                overlay, scratch);
        GdiFlush();
        std::memcpy(out.pixels(), bits, static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    return out;
}

}  // namespace

// The picture with the display is the picture without it, plus the panel blended over it: the game's frame is not
// touched, borders and picture stay where they were.
SILVER_TEST(performance_display_gdi) {
    constexpr int kW = 800, kH = 480;  // borders left and right of the 640x480 picture
    Surface src(640, 480);
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
            src.pixels()[y * src.width() + x] = uint32_t(x % 251) << 16 | uint32_t(y % 241) << 8 | 0x55;
    const std::vector<uint32_t> before(src.pixels(), src.pixels() + size_t(src.width()) * src.height());

    for (const re::perf::Level level : {re::perf::Level::Small, re::perf::Level::Detailed}) {
        re::perf::Display perf;
        perf.set_level(level);
        run_frames(perf);
        const re::perf::Image* panel = perf.image(kW, kH);
        check(panel != nullptr, "there is a panel");
        if (!panel) return;
        const Surface plain = gdi_window(src, kW, kH, nullptr);
        const Surface shown = gdi_window(src, kW, kH, panel);
        Surface want = plain;
        re::perf::blend(*panel, want.pixels(), kW, kH, kW);
        int off = 0, changed = 0;
        for (size_t i = 0; i < size_t(kW) * kH; ++i) {
            off += (shown.pixels()[i] & 0xFFFFFF) != (want.pixels()[i] & 0xFFFFFF) ? 1 : 0;
            changed += (shown.pixels()[i] & 0xFFFFFF) != (plain.pixels()[i] & 0xFFFFFF) ? 1 : 0;
        }
        check(off == 0, "panel over the picture, everything else unchanged, wrong pixels: " + std::to_string(off));
        check(changed > panel->width * panel->height / 2, "the panel is visible");
    }
    check(std::memcmp(before.data(), src.pixels(), before.size() * 4) == 0, "nothing drawn into the game's frame");
}
#endif
