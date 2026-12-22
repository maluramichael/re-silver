#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/vec3.h"
#include "game/input.h"

namespace silver::game {

class GameSession;

// Eingabefolge für unbeaufsichtigte Läufe (-input, docs/module-ablauf.md). Eine Sprache und eine Zeitbasis für
// Spielablauf und -game: Logiktakte zu 1/30 s (kTicksPerSecond), gezählt ab Programmstart. Der Zähler läuft auch,
// während die Spiellogik steht (Menü, Film, Weltkarte), darum treffen dieselben Takte in jedem Lauf dieselbe Stelle.
//
// Befehle, durch ';' oder Zeilenende getrennt, Werte durch ','; "-input @datei" liest sie aus einer Datei, Zeilen mit
// '#' am Anfang sind Kommentare. In Klammern die Dauer in Takten, der folgende Befehl wirkt erst danach.
//   wait,s (s Sekunden zu 30 Takten)   ticks,n (n Takte)
//   click,x,y rclick,x,y ctrlclick,x,y (2: drücken, im nächsten Takt loslassen)   dclick,x,y (4)
//   move,x,y (1)   down,x,y drag,x,y up rdown,x,y rup (1)
//   key,<taste> (1)   type,text (1)
//   hold,<taste> release,<taste> ctrl,1|0 shift,1|0 (0: wirken zusammen mit dem nächsten Befehl)
//   goto,gebiet/raum[,zustand]  var,wort,wert  map  orb,kugel[,stufe]  exit,n|gebiet[/raum]  walk,x,y,z
//   clickzone,art (1, Entwicklerwerkzeuge, apply_input_event)
//   shot,datei.bmp  snapshot,datei.sav  die  end  chronicler  quit (1, führt die Ansicht aus)
// Tasten: esc return space tab quote back del up down pgup pgdn f1 bis f12 oder ein Zeichen.
// Koordinaten in Pixeln der Ausgabe (640 x 480).
enum class InputKind : uint8_t {
    // Maus und Tasten (InputPlayer)
    Press,
    Release,
    RightPress,
    RightRelease,
    Move,
    Key,
    Hold,
    HoldRelease,
    Ctrl,
    Shift,
    Type,
    // Eingriffe in die Session (apply_input_event)
    Goto,
    Var,
    Map,
    Orb,
    Exit,
    Walk,
    ClickZone,
    // Ansicht
    Shot,
    Snapshot,
    Die,
    End,
    Chronicler,
    Quit,
};

struct InputEvent {
    int64_t tick = 0;
    InputKind kind = InputKind::Move;
    int x = 0, y = 0;   // Maus; Goto: x = Zustand; Var: Wort, Wert; Orb: Kugel, Stufe; Exit: Nummer (-1: Name)
    int key = 0;        // Taste; Ctrl/Shift: 0 oder 1
    bool ctrl = false;  // ctrlclick: Strg in diesem Takt gehalten
    std::string text;   // Type, Datei, Raum, Ausgangsziel
    Vec3 point;         // Walk
};

// Wirft std::runtime_error mit dem fehlerhaften Befehl.
std::vector<InputEvent> parse_input_script(const std::string& text);
// "@datei": Inhalt der Datei als eine Zeile von Befehlen (ohne Kommentare), sonst das Argument selbst.
std::string read_input_script(const std::string& argument);

// Setzt die Ereignisse Takt für Takt in InputFrames um (Mauslage, gehaltene Tasten, Flanken).
class InputPlayer {
public:
    InputPlayer() = default;
    explicit InputPlayer(std::vector<InputEvent> events) : events_(std::move(events)) {}

    // Eingabe des Takts `tick` (aufsteigend aufrufen): Maus und Tasten nach `in`, getippte Zeichen an `typed`, alle
    // übrigen Ereignisse an `rest`. Die Ausgabegröße in `in` bleibt, wie sie ist.
    void step(int64_t tick, InputFrame& in, std::string& typed, std::vector<InputEvent>& rest);
    // The game moved the pointer: it stays there until the script moves it again.
    void set_mouse(int x, int y) { mouse_x_ = x, mouse_y_ = y; }
    // Beendet die Folge den Lauf selbst (quit)?
    bool quits() const {
        for (const InputEvent& e : events_)
            if (e.kind == InputKind::Quit) return true;
        return false;
    }

private:
    std::vector<InputEvent> events_;
    size_t next_ = 0;
    int mouse_x_ = 320, mouse_y_ = 240;
    bool left_ = false, right_ = false, ctrl_ = false, shift_ = false;
    bool keys_[256] = {};
};

// Führt ein Ereignis aus, das in die Session eingreift (Goto bis ClickZone), zwischen zwei Takten. ClickZone setzt
// zusätzlich Maus und Klick in `in`. false, wenn das Ereignis nicht dazu gehört; wirft wie die Session.
bool apply_input_event(GameSession& s, const InputEvent& e, InputFrame& in);

}  // namespace silver::game
