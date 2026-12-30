#pragma once
// Time and pause are anvil's (re/clock.h); here only what this game adds for its frame loops.
#include <algorithm>
#include <cstdint>

#include "re/clock.h"
#include "re/timeline.h"

namespace silver {

using re::now_seconds;
using re::sleep_ms;
using re::tick_ms;

// Logic ticks due for a frame, from the clock readings of the last and of this frame. Only their difference counts: a
// double holds it to well under a microsecond after months of uptime, a float would lose whole frames after a day.
inline int frame_ticks(re::Timeline& clock, double last, double now) {
    return clock.due(std::max(0.0, now - last));
}
// Seconds between two tick_ms() readings. Unsigned difference, so it stays right across the wrap after 49.7 days.
inline double seconds_between(uint32_t start_ms, uint32_t now_ms) {
    return (now_ms - start_ms) / 1000.0;
}

}  // namespace silver
