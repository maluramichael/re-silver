#pragma once
#include <string>
#include <vector>

#include "ui/own_text.h"

namespace silver::game {

// Tasten der Steuerung, die der Spieler belegen kann (Karte #3386, Optionen > Tastatur konfigurieren).
// Belegt: global.eng kennt die Beschriftung CON_KEY "Tastatur konfigurieren" und Tastennamen (F1 bis F15, Ziffernblock,
// Pfeile, Strg, Alt usw.) sowie Aktionsnamen (HERO1 bis 3, MAGIC1 bis 3, MISSILE1 bis 4, LST_WEAP, LST_MAGI, LST_RANG,
// MAP ...), das Handbuch S. 14 nennt die Vorgaben dazu (rechte Hand: 1 bis 3, F1 bis F3, F5 bis F8, 7 bis 9, M).
// Wie die Menüseite des Originals aussieht, ist nicht belegt. Die Liste sind die Tasten, die re-silver auswertet;
// Alle wählen, Nächster Held und die modernen Tasten haben eigene Vorgaben.
enum class KeyAction : int {
    Hero1,
    Hero2,
    Hero3,
    SelectAll,
    CycleHero,
    Magic1,
    Magic2,
    Magic3,
    Shots1,
    Shots3,
    Shots5,
    ShotsAll,
    LastWeapon,
    LastMagic,
    LastRanged,
    Map,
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
    RingMenu,
    NextTarget,
    CastTarget,
    CastArea,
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

// Beschriftung der Aktion im Menü (eigene Wahl, deutsch oder englisch) und Schlüssel in silver.ini ("key_<name>", bis
// 0.12.2 "taste_<name>").
std::string action_label(KeyAction a, ui::Lang lang);
std::string action_ini_name(KeyAction a);
std::string action_old_ini_name(KeyAction a);
// Name einer Taste: Buchstaben, Ziffern, F1 bis F12, Leertaste, Pfeile, Tab usw. Leer, wenn die Taste keinen Namen hat.
std::string binding_key_name(int vk);
// Umkehrung ohne Beachtung der Groß- und Kleinschreibung; 0 für unbekannt.
int binding_key_code(const std::string& name);
// Ob eine Taste belegbar ist (kein Esc, keine Maustaste, keine Umschalttaste, ein Name vorhanden).
bool bindable_key(int vk);

}  // namespace silver::game
