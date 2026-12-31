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
// Modern (keys instead of clicks): Ctrl and 1 to 8 choose orb 1 to 8 (fire, ice, life, lightning, earth, acid, time,
// light), KeyAction::CastTarget casts at the nearest enemy in the cone of view (90 degrees, 1,500 units),
// KeyAction::CastArea casts around the hero, F1 to F3 choose the level. The plain digits belong to the heroes.
class MagicInput {
public:
    enum class Scheme : uint8_t { Classic, Modern };
    static constexpr float kPickRadiusPx = 28.0f;  // Abstand Maus zur Figurmitte im Bild (eigene Wahl)

    explicit MagicInput(Scheme s = Scheme::Classic) : scheme_(s) {}
    void set_scheme(Scheme s) { scheme_ = s; }
    Scheme scheme() const { return scheme_; }
    void set_keys(const KeyBindings& k) { keys_ = k; }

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
