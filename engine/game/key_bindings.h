#pragma once
#include <string>
#include <vector>

namespace silver::game {

// Tasten der Steuerung, die der Spieler belegen kann (Karte #3386, Optionen > Tastatur konfigurieren).
// Belegt: global.eng kennt die Beschriftung CON_KEY "Tastatur konfigurieren" und Tastennamen (F1 bis F15, Ziffernblock,
// Pfeile, Strg, Alt usw.) sowie Aktionsnamen (HERO1 bis 3, FND_TARG, LST_WEAP ...). Wie das Original-Menü aussieht und
// welche Tasten es vorbelegt, ist nicht belegt; die Liste hier sind die Tasten, die re-silver heute auswertet, mit
// ihrer bisherigen Belegung als Vorgabe (eigene Wahl).
enum class KeyAction : int {
    Hero1,
    Hero2,
    Hero3,
    SelectAll,
    CycleHero,
    Forward,
    Back,
    Left,
    Right,
    Slash,
    SwipeLeft,
    SwipeRight,
    Lunge,
    Backslash,
    Special,
    Ranged,
    Dodge,
    Shield,
    Count
};
constexpr int kKeyActionCount = int(KeyAction::Count);

// Belegung: Virtual-Key-Code je Aktion, 0 = unbelegt.
struct KeyBindings {
    int vk[kKeyActionCount] = {};
    KeyBindings();
    int operator[](KeyAction a) const { return vk[int(a)]; }
    bool operator==(const KeyBindings& o) const;
    bool operator!=(const KeyBindings& o) const { return !(*this == o); }
    // Taste vk der Aktion a geben; eine andere Aktion, die sie hatte, bekommt die bisherige Taste von a (Tausch).
    void assign(KeyAction a, int key);
};

// Beschriftung der Aktion im Menü (deutsch, eigene Wahl) und Schlüssel in silver.ini ("taste_<name>").
std::string action_label(KeyAction a);
std::string action_ini_name(KeyAction a);
// Name einer Taste: Buchstaben, Ziffern, F1 bis F12, Leertaste, Pfeile, Tab usw. Leer, wenn die Taste keinen Namen hat.
std::string binding_key_name(int vk);
// Umkehrung ohne Beachtung der Groß- und Kleinschreibung; 0 für unbekannt.
int binding_key_code(const std::string& name);
// Ob eine Taste belegbar ist (kein Esc, keine Maustaste, keine Umschalttaste, ein Name vorhanden).
bool bindable_key(int vk);

}  // namespace silver::game
