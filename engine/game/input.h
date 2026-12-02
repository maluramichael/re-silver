#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "game/command.h"
#include "ui/ui_input.h"

namespace silver::game {

class GameSession;

// Eingabe eines Bilds, ohne Fenster: Maus und Tasten wie in ui::UiInput, dazu gehaltene Umschalttasten. Die
// Mauslage ist in Pixeln der Ausgabe; `output_w/h` ist die Ausgabegröße, die Logik rechnet über das Sichtfenster
// (GameSession::viewport) in Hintergrundpixel um (Breitbild und 4K später: Ausgabe und Sicht dürfen abweichen).
struct InputFrame {
    ui::UiInput ui;
    bool alt = false, ctrl = false, shift = false;
    int output_w = 640, output_h = 480;
};

// Was unter der Maus liegt (für den Mauszeiger: Ausgangssymbol, gesperrter Ausgang, Handbuch S. 6).
struct Hover {
    enum class Kind { None, Floor, Exit, ExitBlocked, Talk };
    Kind kind = Kind::None;
    int exit = -1;
    int32_t actor = 0;  // Talk: Figur, die ein Klick anspricht (Mund-Zeiger, Handbuch S. 15)
};

// Austauschbares Eingabeschema: übersetzt Maus und Tasten in Commands. Die Logik kennt nur Commands.
// Heute: ClassicInput (Handbuch S. 6). Später: ein modernes Schema mit WASD relativ zur Kamera (Command::MoveDir),
// Umschalt zum Laufen und Aktionstasten (Command::Action ohne Klickziel), docs/module-spiel.md.
class InputScheme {
public:
    virtual ~InputScheme() = default;
    virtual void update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) = 0;
    virtual Hover hover() const { return hover_; }

protected:
    Hover hover_;
};

// Klassische Steuerung nach Handbuch S. 6: Linksklick auf den Boden geht, Doppelklick läuft, Klick auf das
// Ausgangssymbol geht hinaus (gesperrt: nichts), Tasten 1 bis 3 wählen einen Helden (mit Alt: hinzufügen),
// ' wählt alle, Tab macht den nächsten gewählten zum primären Helden.
class ClassicInput : public InputScheme {
public:
    // Doppelklick: zweiter Druck höchstens so viele Sekunden und Pixel nach dem ersten (eigene Wahl; Windows nimmt
    // 0,5 s und 4 Pixel vor).
    static constexpr double kDoubleClickSeconds = 0.4;
    static constexpr int kDoubleClickPixels = 8;

    void update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) override;

private:
    double last_click_ = -10;
    int last_x_ = -1000, last_y_ = -1000;
};

// Bildschirm (Ausgabepixel) nach Hintergrundpixel über Sichtfenster und Ausschnitt.
void output_to_background(const GameSession& s, const InputFrame& in, int x, int y, int& bx, int& by);
// Ausgang unter einem Hintergrundpixel (Türfläche projiziert, nächste zur Kamera), -1 wenn keiner.
int exit_at(const GameSession& s, int bg_x, int bg_y);
// Figur unter einem Hintergrundpixel, die man ansprechen kann (GameSession::can_talk), 0 wenn keine. Trefferfläche:
// Rechteck um Füße und Kopf im Bild (Höhe 220 Einheiten, Breite 45 % der Höhe; eigene Wahl, David ist 231 groß).
int32_t talk_actor_at(const GameSession& s, int bg_x, int bg_y);

}  // namespace silver::game
