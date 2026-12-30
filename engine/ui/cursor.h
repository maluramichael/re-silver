#pragma once
#include "assets/image.h"
#include "ui/sprite_anim.h"
#include "ui/sprite_set.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Mauszeiger aus sprites/mouse.spr (39 Bilder, Lauflängen). Bilder nach Ansicht (Bildbeleg ui-sprites-mouse.png)
// und Handbuch S. 6 bis 15 zugeordnet; die Zuordnung zur Spielsituation ist vermutet:
//   0 Pfeil, 1-8 Rollpfeile (oben, unten, links, rechts, dann die vier Ecken), 9 Mund (Sprechen), 10 Tür mit
//   Sperrzeichen (Ausgang gesperrt), 11 Tür mit Pfeil (Ausgang), 12 Schwert (Angriff), 13 Lupe, 14 Figur mit
//   Flügeln, 15 Truhe, 16 Hand (Aufheben), 17 greifende Hand, 18 Hand gerastert, 21 rotes Kreuz, 22 zeigende Hand,
//   23 Buch (nur zuschauen, belegt: silver.exe 0x49996c, game/scene_pointer.h), 24 Tür, 29 Schwert, 32 dunkle Hand,
//   33 Hand mit grünem Schein (Flächenzauber, Handbuch S. 13), 34 Hand mit rotem Schein (Fernzauber),
//   37 dunkle greifende Hand, 38 dunkles Schwert.
// Die einzige Animation (Bilder 25 26 27 28 27 26, Verzögerung 12, Schleife) zeigt auf 1x1-Platzhalter: belegt,
// Zweck offen. Der Zeiger spielt sie trotzdem ab (Kind::Animated), sichtbar ist dann nichts.
// Hotspot ist der Anker des Bildes (links/oben im Bildkopf, sprite_set.h).
class MouseCursor {
public:
    enum Kind : int {
        Arrow = 0,
        ScrollUp = 1,
        ScrollDown = 2,
        ScrollLeft = 3,
        ScrollRight = 4,
        Talk = 9,
        ExitBlocked = 10,
        Exit = 11,
        Attack = 12,
        Look = 13,
        Hero = 14,
        Chest = 15,
        Take = 16,
        Grab = 17,
        Forbidden = 21,
        Point = 22,
        Book = 23,
        Door = 24,
        AreaMagic = 33,
        RangedMagic = 34,
        Animated = -1
    };

    explicit MouseCursor(const SpriteSet& mouse);

    void set_kind(int kind) { kind_ = kind; }
    int kind() const { return kind_; }
    // Bildnummer, die gerade gezeigt wird (bei Animated aus dem Animationsprogramm).
    int frame() const;
    // `seconds` ist die Zeit der einen Zeitquelle (re::Timeline in der Spielschleife). Das Bild der Animation hängt nur
    // an ihr, nicht daran, seit wann oder wie oft gezeichnet wird (re-playbook Abschnitt 28).
    void update(double seconds);
    void draw(Surface& s, const Palette& pal, int x, int y) const;

private:
    const SpriteSet& mouse_;
    int kind_ = Arrow;
    SpriteAnimPlayer anim_;
};

}  // namespace silver::ui
