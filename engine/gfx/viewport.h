#pragma once
// Wie das Spielbild (640x480) in das Fenster oder den Bildschirm kommt: Lage, Größe, Ränder. Die Rechnung steht in
// anvil (re/viewport.h, dort beschrieben und getestet), hier nur unter den Namen dieses Projekts. Regeln wie in allen
// Nachbauten, damit sich alle gleich verhalten (docs/module-anzeige.md).
#include "re/viewport.h"

namespace silver {

using re::fit_view;
using re::make_backdrop;
using re::ViewRect;
using re::window_to_image;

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
