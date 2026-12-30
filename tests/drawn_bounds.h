#pragma once
#include <algorithm>

#include "gfx/surface.h"
#include "ui/widgets.h"

namespace silver::test {

// Smallest rectangle around everything drawn between the rows top and bottom of a 640x480 picture.
inline ui::Rect drawn_bounds(const Surface& s, int top, int bottom) {
    int x0 = 640, y0 = 480, x1 = 0, y1 = 0;
    for (int y = top; y < bottom; ++y)
        for (int x = 0; x < 640; ++x) {
            if (!s.pixels()[y * 640 + x]) continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x + 1);
            y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
        }
    return {x0, y0, x1 - x0, y1 - y0};
}

}  // namespace silver::test
