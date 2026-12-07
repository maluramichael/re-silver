#include "ui/showcase_banner.h"

#include <algorithm>

#include "gfx/surface.h"
#include "ui/ui_assets.h"

namespace silver::ui {

Rect draw_showcase_banner(Surface& s, const UiAssets& assets, const std::vector<std::string>& lines) {
    const Font& font = assets.font("systfont");
    const int pad = 4;
    int width = 0;
    for (const std::string& line : lines) width = std::max(width, font.text_width(line));
    Rect box{0, 0, std::min(width + 2 * pad, s.width()), int(lines.size()) * font.line_height() + 2 * pad};
    box.x = s.width() - box.w;
    s.fill_rect(box.x, box.y, box.w, box.h, rgb(0, 0, 0));
    int y = box.y + pad;
    for (const std::string& line : lines) {
        font.draw(s, assets.palette(), box.x + pad, y, line);
        y += font.line_height();
    }
    return box;
}

}  // namespace silver::ui
