#pragma once
// Zeit und Pause ohne Windows-Kopf: Millisekundentakt für Ansichten und Hauptschleife, Sekundenzähler für die
// Bildbremse. Windows: GetTickCount, QueryPerformanceCounter, Sleep (auf XP vorhanden); sonst std::chrono.
#include <cstdint>

namespace silver {

// Millisekunden seit einem festen Zeitpunkt (läuft nach rund 49 Tagen über wie GetTickCount, nur Differenzen nutzen).
uint32_t tick_ms();
// Sekunden seit einem festen Zeitpunkt, hochauflösend und monoton.
double now_seconds();
void sleep_ms(uint32_t ms);

}  // namespace silver
