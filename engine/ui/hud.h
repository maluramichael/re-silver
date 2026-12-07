#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ui/sprite_anim.h"
#include "ui/ui_assets.h"
#include "ui/ui_input.h"
#include "ui/ui_state.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Die acht Kugeln (Handbuch S. 13). Reihenfolge wie in sprites/sprites.sct; Bild im Kreismenü aus p_main.spr
// und Name aus global.eng nach Ansicht zugeordnet (vermutet).
struct OrbInfo {
    const char* sheet;     // animierte Kugel (16 Bilder, Animation 0)
    int pie_frame;         // p_main.spr
    const char* name_key;  // global.eng
};
extern const OrbInfo kOrbs[8];

struct HudAction {
    enum Kind { None, SelectHero, AddHero };
    Kind kind = None;
    int hero = -1;
};

// Spieloberfläche im Raum (Handbuch S. 8 und 9): oben links die Porträts der Gruppe (c_ports.spr, 22x30), der
// direkt gesteuerte Held mit grünem, ausgewählte mit blauem Rahmen; darunter drei Balken (c_panel.spr: Hintergrund
// Bild 17, Füllungen 18 bis 28): Leben grün bis rot (23 bis 27), Magie weiß bis dunkelblau (18 bis 22), Schild
// lila (28). Die Farbfolge der Füllbilder passt genau zur Beschreibung im Handbuch (belegt als Bildinhalt), die
// Schwellen sind vermutet. Oben rechts: zuletzt aufgehobener Gegenstand und Spezialangriff.
// Lage der Teile: eigene Wahl (vermutet).
class Hud {
public:
    explicit Hud(const UiAssets& assets);

    // Klick auf ein Porträt wählt den Helden (Handbuch S. 6: "Click on a hero"), mit Alt fügt er hinzu (die Taste
    // liefert UiInput nicht, darum hier: rechte Taste = hinzufügen, vermutet).
    HudAction update(const UiInput& in, const PartyView& party);
    void draw(Surface& s, const PartyView& party, double seconds) const;
    // Rechteck des Porträts von Held i (Trefferprüfung).
    Rect portrait_rect(int i) const;

private:
    const UiAssets& assets_;
};

// Porträt in c_ports.spr nach dem Ordner der Figur (chars/<ordner>), eine Stelle für Leiste, Dialog und Kreismenü.
// Zuordnung nach Ansicht des Blatts (Bildbeleg 3296, vermutet): 0 Cagen (Mann mit Hut), 1 Chiaro (grüne Haare),
// 2 David, 3 Vivienne (rote Haare), 4 Jug (Glatze, Bart), 5 Sekune. Unbekannte Figuren: -1 (kein Porträt).
int hero_portrait(const std::string& folder);

// Großbuchstabe in Windows-1252 (smalfont hat keine kleinen).
uint8_t upper_1252(uint8_t c);

// Name eines Gegenstands für die Anzeige oben rechts: Großbuchstaben, ein Wort je Zeile (Exe 0x504cf0).
std::vector<std::string> item_name_lines(const std::string& name);

// Bild für einen Balken: Leben, Magie oder Schild bei einem Anteil 0 bis 1.
int health_bar_frame(double fraction);
int magic_bar_frame(double fraction);
constexpr int kShieldBarFrame = 28;

// "LEVELUP" aus global.eng nach einem gewonnenen Bosskampf (Skriptfunktion 308): x = 328 - Breite / 2, y = 230, die
// Farbe wechselt alle 16 Takte (Exe 0x50cd00, 0x50cd80, 0x50d090). Die zwei Farben sind vermutet. Der deutschen
// global.eng fehlt der Schlüssel: dann steht "LEVELUP" da. ticks_left 0: nichts.
void draw_level_up(Surface& s, const UiAssets& assets, int ticks_left);

}  // namespace silver::ui
