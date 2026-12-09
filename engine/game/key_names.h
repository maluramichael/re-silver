#pragma once
#include <string>
#include <vector>

namespace silver::game {

constexpr int kDefaultMenuKey = 0x79;  // VK_F10

// Tasten, die als Taste des internen Menüs wählbar sind: F1 bis F12, Einfg, Pos1, Ende, Pause und die Taste links
// neben der 1 (VK_OEM_3). Sie liegen im Spiel und auf den Seiten des Ablaufs nirgends auf einer Aufgabe (Esc, Enter,
// Leertaste, Pfeile, Entf, Bild auf/ab, Buchstaben und Ziffern gehören dem Spiel oder dem Tippen von Namen).
const std::vector<int>& menu_key_choices();

// Name einer wählbaren Taste für silver.ini ("F10", "Insert", "Home", "End", "Pause", "Backquote"), sonst leer.
std::string key_name(int vk);
// Umkehrung ohne Beachtung der Groß- und Kleinschreibung; -1 für alles, was keine wählbare Taste benennt.
int key_code(const std::string& name);

}  // namespace silver::game
