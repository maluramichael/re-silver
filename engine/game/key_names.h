#pragma once
#include <string>
#include <vector>

namespace silver::game {

constexpr int kDefaultMenuKey = 0x79;  // VK_F10

// Tasten, die als Taste des internen Menüs wählbar sind: F4, F9 bis F12, Einfg, Pos1, Ende und Pause. Sie liegen im
// Spiel und auf den Seiten des Ablaufs nirgends auf einer Aufgabe (belegt durch die Suche nach Tastencodes in
// engine/game: F1 bis F3 wählen im klassischen Schema die Kugel (magic_input.cpp), F5 bis F8 die Schüsse der
// Gefährten (combat_input.cpp); Esc, Enter, Leertaste, Pfeile, Entf, Tab, Bild auf/ab, Buchstaben, Ziffern und die
// Taste für "alle wählen" gehören dem Spiel oder dem Tippen von Namen). Eine Taste links neben der 1 gibt es nicht
// zur Wahl: ihr Code hängt vom Tastaturlayout ab.
const std::vector<int>& menu_key_choices();

// Name einer wählbaren Taste für silver.ini ("F10", "Insert", "Home", "End", "Pause"), sonst leer.
std::string key_name(int vk);
// Umkehrung ohne Beachtung der Groß- und Kleinschreibung; -1 für alles, was keine wählbare Taste benennt.
int key_code(const std::string& name);

}  // namespace silver::game
