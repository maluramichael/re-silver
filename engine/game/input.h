#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "game/command.h"
#include "game/key_bindings.h"
#include "ui/ui_input.h"
#include "world/navigation.h"

namespace silver::game {

class GameSession;

// Eingabe eines Bilds, ohne Fenster: Maus und Tasten wie in ui::UiInput, dazu gehaltene Umschalttasten. Die
// Mauslage ist in Pixeln der Ausgabe; `output_w/h` ist die Ausgabegröße, die Logik rechnet über das Sichtfenster
// (GameSession::viewport) in Hintergrundpixel um (Breitbild und 4K später: Ausgabe und Sicht dürfen abweichen).
struct InputFrame {
    ui::UiInput ui;
    bool alt = false, ctrl = false, shift = false;
    int output_w = 640, output_h = 480;
    int ui_dx = 0;  // Breitbild: ui.mouse_x ist um so viel verschoben (Oberfläche mittig), die Welt zählt es dazu
    bool key_down[256] = {};  // gehaltene Tasten (Virtual-Key-Codes), für das moderne Schema (WASD, Schild)
};

// Was unter der Maus liegt (für den Mauszeiger: Ausgangssymbol, gesperrter Ausgang, Handbuch S. 6).
struct Hover {
    enum class Kind { None, Floor, Exit, ExitBlocked, Talk, Enemy };
    Kind kind = Kind::None;
    int exit = -1;
    // Talk: Figur, die ein Klick anspricht (Mund-Zeiger, Handbuch S. 15); Enemy: Figur unter der Maus (mit Strg oder
    // Umschalt, Handbuch S. 7: Schwertsymbol).
    int32_t actor = 0;
};

// Austauschbares Eingabeschema: übersetzt Maus und Tasten in Commands. Die Logik kennt nur Commands.
// Schemas: ClassicInput (Handbuch S. 6) und das moderne in game/modern_input.h, docs/module-spiel.md.
class InputScheme {
public:
    virtual ~InputScheme() = default;
    virtual void update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) = 0;
    virtual Hover hover() const { return hover_; }
    // Belegung der wählbaren Tasten (Karte #3386); Vorgabe sind die bisherigen Tasten.
    void set_keys(const KeyBindings& k) { keys_ = k; }
    const KeyBindings& keys() const { return keys_; }

protected:
    Hover hover_;

private:
    KeyBindings keys_;
};

// Klassische Steuerung nach Handbuch S. 6: Linksklick auf den Boden geht, Doppelklick läuft, Klick auf das
// Ausgangssymbol geht hinaus (gesperrt: nichts), Tasten 1 bis 3 wählen einen Helden (mit Alt: hinzufügen),
// ' wählt alle, Tab macht den nächsten gewählten zum primären Helden.
//
// Kampf (Handbuch S. 6 und 7, engine/game/combat_input.cpp): Strg plus Klick schneller Hieb; Strg und linke Taste
// gehalten, Maus nach links/rechts/vorn/hinten: Schwung links/rechts, Ausfall, Rückhand; Strg und linke Taste lange
// gehalten: Spezialangriff; Strg und rechte Taste kurz: Ausweichen, gehalten: Schild; Strg plus Klick mit Fernwaffe:
// Schuss. Umschalt wirkt wie Strg mit größerer Zielfläche um den Gegner.
class ClassicInput : public InputScheme {
public:
    // Doppelklick: zweiter Druck höchstens so viele Sekunden und Pixel nach dem ersten (eigene Wahl; Windows nimmt
    // 0,5 s und 4 Pixel vor).
    static constexpr double kDoubleClickSeconds = 0.4;
    static constexpr int kDoubleClickPixels = 8;
    // Kampfgesten (eigene Wahl, das Handbuch nennt keine Zahlen): Mausweg für einen Schwung, Haltezeit für den
    // Spezialangriff, Grenze zwischen Tippen (Ausweichen) und Halten (Schild), Zielfläche um eine Figur.
    static constexpr int kSwipePixels = 24;
    static constexpr double kSpecialSeconds = 0.6;
    static constexpr double kTapSeconds = 0.25;
    static constexpr int kTargetMargin = 6;
    static constexpr int kTargetMarginShift = 28;

    void update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) override;

protected:
    // Die Schritte von update: Heldentasten, was unter der Maus liegt (füllt hover_, liefert den Bodenpunkt) und
    // der Klick in die Welt.
    void select_heroes(const InputFrame& in, std::vector<Command>& out);
    FloorHit update_hover(const InputFrame& in, const GameSession& s);
    void click_world(const InputFrame& in, const GameSession& s, const FloorHit& hit, std::vector<Command>& out);
    void update_shots(const InputFrame& in, std::vector<Command>& out);
    // Strg-Gesten; true, wenn die Maus gerade für den Kampf benutzt wird (dann kein Gehen).
    bool update_combat(const InputFrame& in, const GameSession& s, std::vector<Command>& out);

private:
    double last_click_ = -10;
    int last_x_ = -1000, last_y_ = -1000;
    // Laufende Geste der linken Taste
    bool l_active_ = false, l_done_ = false;
    int l_x_ = 0, l_y_ = 0;
    double l_time_ = 0;
    int32_t l_target_ = 0;
    // Laufende Geste der rechten Taste
    bool r_active_ = false, r_shield_ = false;
    double r_time_ = 0;
};

// Figur unter einem Hintergrundpixel (Umriss aus Fuß- und Kopfpunkt, Rand margin Pixel), die nächste zur Kamera;
// ohne Helden der Gruppe und ohne Tote. 0, wenn keine.
int32_t actor_at(const GameSession& s, int bg_x, int bg_y, int margin);
// Raumpunkt unter einem Hintergrundpixel: Zielfläche, sonst Boden. false, wenn dort keins von beiden ist.
bool floor_point_at(const GameSession& s, int bg_x, int bg_y, Vec3& p);
// The quick attack of the primary hero: a shot with a ranged weapon ready in his hand, else a slash (manual p. 7).
Command::Action quick_attack(const GameSession& s);
// An action on a figure, without one on the room point under the background pixel.
Command act_at(const GameSession& s, Command::Action action, int32_t target, int bg_x, int bg_y);
// Waagrechte Richtungen der Raumkamera in der Bodenebene (Länge 1): rechts im Bild und in die Tiefe.
void camera_ground_axes(const GameSession& s, Vec3& right, Vec3& forward);

// Bildschirm (Ausgabepixel) nach Hintergrundpixel über Sichtfenster und Ausschnitt.
void output_to_background(const GameSession& s, const InputFrame& in, int x, int y, int& bx, int& by);
// Ausgang unter einem Hintergrundpixel (Türfläche projiziert, nächste zur Kamera), -1 wenn keiner.
int exit_at(const GameSession& s, int bg_x, int bg_y);
// F5 to F8: how many shots a companion may fire on its own, 1, 3, 5 or -1 without a limit (manual p. 7).
bool shots_key(const ui::UiInput& u, const KeyBindings& keys, int& shots);
// Figur unter einem Hintergrundpixel, die man ansprechen kann (GameSession::can_talk), 0 wenn keine. Trefferfläche:
// Rechteck um Füße und Kopf im Bild (Höhe 220 Einheiten, Breite 45 % der Höhe; eigene Wahl, David ist 231 groß).
int32_t talk_actor_at(const GameSession& s, int bg_x, int bg_y);

}  // namespace silver::game
