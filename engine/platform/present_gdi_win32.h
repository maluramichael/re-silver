#pragma once
#include <cstdint>
#include <vector>

#include "platform/os.h"
#include "re/perf.h"

namespace silver {

class Surface;

// Draws s into a DC of the size dst_w x dst_h: centred by fit_view (gfx/viewport.h), borders black or blurred (scratch
// keeps the picture of the borders). Used by Presenter, in tests with a memory DC.
// overlay: the performance display, drawn over the picture (nullptr: none).
void present_surface(HDC dc, int dst_w, int dst_h, const Surface& s, bool integer, bool blur,
                     std::vector<uint32_t>& scratch, const re::perf::Image* overlay = nullptr);

}  // namespace silver
