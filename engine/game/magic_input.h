#pragma once
#include <cstdint>
#include <vector>

#include "game/command.h"
#include "game/input.h"

namespace silver::game {

class GameSession;

// Bedienung der Magie (docs/module-magie.md, Abschnitt Bedienung). Ergänzt das Eingabeschema (ClassicInput des
// Spielkerns, das Kampfschema des Kampf-Bausteins): läuft vor ihm und meldet, ob es einen Klick verbraucht hat.
//
// Klassisch (Handbuch S. 13 und 14):
//   - Strg gehalten, Maus über einem Gegner: Hand mit rotem Schein; Linksklick wirkt den Fernzauber auf ihn.
//   - Strg gehalten, Maus über dem Zaubernden: Hand mit grünem Schein; Linksklick wirkt den Flächenzauber.
//   - Strg und Linksklick auf den Boden: Fernzauber auf den Punkt (eigene Wahl, das Handbuch nennt nur Ziele).
//   - F1, F2, F3: Stufe 1 bis 3 der ausgerüsteten Kugel; 8: zuletzt benutzte Kugel ("Select Last Magic").
//   - Die Kugel selbst wählt das Kreismenü (Untermenü Kugeln, ui/pie_menu) mit Command::select_orb.
//   Nur wenn der primäre Held eine Kugel trägt; sonst gehört Strg plus Klick dem Kampf.
// Modern (vorbereitet, 02.12.2026: Aktionstasten statt Klicken): Tasten 1 bis 8 wählen Kugel 1 bis 8
// (Reihenfolge Feuer, Eis, Leben, Blitz, Erde, Säure, Zeit, Licht), Q wirkt den Fernzauber auf den nächsten Gegner
// im Blickkegel (90 Grad, 1.500 Einheiten), E den Flächenzauber, F1 bis F3 die Stufe.
class MagicInput {
public:
    enum class Scheme : uint8_t { Classic, Modern };
    static constexpr float kPickRadiusPx = 28.0f;  // Abstand Maus zur Figurmitte im Bild (eigene Wahl)

    explicit MagicInput(Scheme s = Scheme::Classic) : scheme_(s) {}
    void set_scheme(Scheme s) { scheme_ = s; }
    Scheme scheme() const { return scheme_; }
    void set_keys(const KeyBindings& k) { keys_ = k; }  // Magiestufen und voriger Zauber (Karte #3386)

    // Hängt Befehle an out. Rückgabe true: der Linksklick dieses Bilds gehört der Magie (nicht weiterreichen).
    bool update(const InputFrame& in, const GameSession& s, std::vector<Command>& out);
    // Mauszeiger, den die Magie gerade verlangt (ui::MouseCursor::RangedMagic 34, AreaMagic 33), -1 keiner.
    int cursor() const { return cursor_; }

    // Figur unter einer Bildschirmlage (Brusthöhe projiziert), 0 keine. Für Tests offen.
    static int32_t actor_at(const GameSession& s, const InputFrame& in, int x, int y);
    // Nächster Gegner im Blickkegel des primären Helden, 0 keiner.
    static int32_t enemy_in_front(const GameSession& s);

private:
    Scheme scheme_;
    KeyBindings keys_;
    int cursor_ = -1;
};

}  // namespace silver::game
