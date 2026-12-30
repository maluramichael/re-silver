#pragma once
// Zeit und Pause ohne Windows-Kopf: Millisekundentakt für Ansichten und Hauptschleife, Sekundenzähler für die
// Bildbremse. Windows: GetTickCount, QueryPerformanceCounter, Sleep (auf XP vorhanden); sonst std::chrono.
#include <algorithm>
#include <cstdint>

#include "re/timeline.h"

namespace silver {

// Millisekunden seit einem festen Zeitpunkt (läuft nach rund 49 Tagen über wie GetTickCount, nur Differenzen nutzen).
uint32_t tick_ms();
// Sekunden seit einem festen Zeitpunkt, hochauflösend und monoton.
double now_seconds();
void sleep_ms(uint32_t ms);

// Logic ticks due for a frame, from the clock readings of the last and of this frame. Only their difference counts: a
// double holds it to well under a microsecond after months of uptime, a float would lose whole frames after a day.
inline int frame_ticks(re::Timeline& clock, double last, double now) {
    return clock.due(std::max(0.0, now - last));
}
// Seconds between two tick_ms() readings. Unsigned difference, so it stays right across the wrap after 49.7 days.
inline double seconds_between(uint32_t start_ms, uint32_t now_ms) {
    return uint32_t(now_ms - start_ms) / 1000.0;
}

}  // namespace silver
