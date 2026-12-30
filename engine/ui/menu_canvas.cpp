#include "ui/menu_canvas.h"

#include <algorithm>

#include "assets/image.h"
#include "gfx/surface.h"
#include "ui/sprite_set.h"

namespace silver::ui {

namespace {

constexpr int kAlphaOpaque = 255;
constexpr int kAlphaSteps = 256;
constexpr std::uint32_t kDisabledRow = 0xFF606060;  // the colour Menu::draw (re/menu.h) gives a disabled row

int channel(std::uint32_t argb, int shift) {
    return static_cast<int>((argb >> shift) & 0xff);
}

}  // namespace

const Palette& menu_palette_for(const UiAssets& assets, std::uint32_t argb) {
    const int red = channel(argb, 16), green = channel(argb, 8), blue = channel(argb, 0);
    if (red >= 0xf0 && green >= 0xf0) return assets.text_palette(TextColor::Brown);
    if ((red + green + blue) / 3 >= 0xa0) return assets.text_palette(TextColor::Grey);
    return assets.text_palette(TextColor::Purple1);
}

re::menu::Canvas make_measure_canvas(const UiAssets& assets, int scale) {
    const Font& font = assets.font("font");
    re::menu::Canvas c;
    c.fill = [](int, int, int, int, std::uint32_t) {};
    c.text = [](int, int, const std::string&, std::uint32_t) {};
    // Das interne Menü zeigt nur eigene Texte.
    const Lang lang = assets.lang();
    c.text_width = [&font, lang](const std::string& text) { return font.text_width(latin(lang, text)); };
    const int line = font.line_height() + 2;
    c.char_h = std::max(1, (line + scale - 1) / scale - 2);
    return c;
}

re::menu::Canvas make_menu_canvas(Surface& s, const UiAssets& assets, int scale) {
    const Font& font = assets.font("font");
    re::menu::Canvas c = make_measure_canvas(assets, scale);
    c.fill = [&s](int x, int y, int w, int h, std::uint32_t argb) {
        const int alpha = channel(argb, 24) * kAlphaSteps / kAlphaOpaque;
        shade_rect(s, Rect{x, y, w, h}, argb & 0xffffffu, alpha);
    };
    c.text = [&s, &assets, &font](int x, int y, const std::string& text, std::uint32_t argb) {
        if (argb != kDisabledRow) {
            font.draw(s, menu_palette_for(assets, argb), x, y, latin(assets.lang(), text));
            return;
        }
        Palette dim = assets.text_palette(TextColor::Grey);  // the game's font has no dark grey of its own
        for (std::uint8_t& value : dim.rgb) value /= 2;
        font.draw(s, dim, x, y, latin(assets.lang(), text));
    };
    return c;
}

}  // namespace silver::ui
