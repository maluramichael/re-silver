#pragma once
// Wie das Spielbild (640x480) in das Fenster oder den Bildschirm kommt: Lage, Größe, Ränder. Die Rechnung steht in
// anvil (re/viewport.h, dort beschrieben und getestet), hier nur unter den Namen dieses Projekts. Regeln wie in allen
// Nachbauten, damit sich alle gleich verhalten (docs/module-anzeige.md).
#include "re/viewport.h"

namespace silver {

using re::fit_view;
using re::make_backdrop;
using re::ViewRect;

// The way back: which pixel of the image (src_w x src_h, shown in r) window pixel px, py shows, clamped to the image.
// Goes through the centre of the window pixel, like the nearest sampling that draws the image. Without the half pixel
// a click at a fractional factor lands up to one image pixel too far left or up.
// NOLINTNEXTLINE(readability-function-size): a pure mapping, its seven values are the whole input and output.
inline void window_to_image(const ViewRect& r, int src_w, int src_h, int px, int py, int& x, int& y) {
    const auto map = [](int p, int origin, int size, int src) {
        if (size <= 0 || src <= 0 || p < origin) return 0;
        const int v = int((2LL * (p - origin) + 1) * src / (2LL * size));
        return v < src ? v : src - 1;
    };
    x = map(px, r.x, r.w, src_w);
    y = map(py, r.y, r.h, src_h);
}

// A window pixel that shows pixel x, y of the image: window_to_image leads back to it when nothing is shown smaller.
// NOLINTNEXTLINE(readability-function-size): the counterpart of window_to_image, same values.
inline void image_to_window(const ViewRect& r, int src_w, int src_h, int x, int y, int& px, int& py) {
    const auto map = [](int v, int origin, int size, int src) {
        return src <= 0 ? origin : origin + int((2LL * v + 1) * size / (2LL * src));
    };
    px = map(x, r.x, r.w, src_w);
    py = map(y, r.y, r.h, src_h);
}

}  // namespace silver
