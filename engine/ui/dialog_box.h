#pragma once
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "ui/font.h"
#include "ui/ui_assets.h"
#include "ui/ui_input.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Ablauf eines Dialogs aus einer ENG (docs/module-oberflaeche.md, Abschnitt Dialoge). Belegt an allen 119 ENG:
//   Ereignis (Name, Auslöser)  -> Themen (Namen)  -> Einträge (Namen)
// Ein Eintrag ist eine Antwort (Sprecher, Farbe, Text) oder eine Aktion ohne Antwort: BREAKn (244-mal),
// INTERUPT (64) und INTERUPn (8). Skripte starten Dialoge mit start_dialog("S_DvdJan", "NULL") (silver-sct
// Katalog Funktion 75): Ereignisname ohne Rücksicht auf Groß-/Kleinschreibung, zweiter Wert ist der Auslöser.
// Hat ein Ereignis mehrere Themen, wählt die Spiellogik eines (load_dialog_by_number, load_next_dialog, Funktion
// 269 und 110 laut Katalog); hier per Nummer.
// Vorzeichen vor Antwortnamen (eigener Befund, Text der Antworten passt dazu):
//   ?  Frage an den Spieler (33 Antworten, alle Texte enden mit "?"): danach Ja/Nein (Haken und Kreuz aus
//      font.spr Bild 4 und 3). Die Antwort geht an die Spiellogik; die ENG haben passende Ereignisse wie
//      B_DVDYES und B_DVDNO.
//   +  Gefährtenwahl ("Wählt Eure Gefährten aus.", 10 Antworten)
//   $  Händler ("Sucht euch aus, was ihr gebrauchen könnt.", 4 Antworten)
struct DialogStep {
    enum Kind { Line, Action };
    Kind kind = Line;
    std::string name;       // Antwort- oder Aktionsname
    std::string speaker;    // Figur (DAVID, JANITOR, ...)
    TextColor color = TextColor::Grey;
    bool color_known = true;
    std::string text;       // Windows-1252 mit \f und \r
    char prompt = 0;        // '?', '+', '$' oder 0
};

struct DialogScript {
    std::string event;
    std::string trigger;
    std::string topic;
    std::vector<DialogStep> steps;
};

// Sucht das Ereignis (Name und Auslöser ohne Groß-/Kleinschreibung, Auslöser leer = erstes mit dem Namen) und
// baut die Schritte des Themas Nummer topic_index. Wirft std::runtime_error, wenn es das Ereignis nicht gibt.
DialogScript build_dialog(const Dialog& d, const std::string& event, const std::string& trigger = {},
                          size_t topic_index = 0);
// Alle Ereignisse einer ENG als "NAME:AUSLÖSER".
std::vector<std::string> dialog_events(const Dialog& d);

struct DialogAction {
    enum Kind { None, Finished, Action, Answer, ChooseHeroes, Trade };
    Kind kind = None;
    std::string name;   // Aktion (BREAK1) oder Antwortname der Frage
    bool yes = false;   // bei Answer
};

// Dialogfenster: unten ein dunkles Feld, links das Porträt (falls bekannt), Text in font.spr in der Farbe des
// Sprechers, Seite für Seite. Linke Taste oder Leertaste blättert weiter (Handbuch S. 15); bei einer Frage
// erscheinen Ja/Nein. Lage und Schrift: eigene Wahl (vermutet).
class DialogPanel {
public:
    explicit DialogPanel(const UiAssets& assets);

    void start(DialogScript script);
    bool active() const { return active_; }
    const DialogScript& script() const { return script_; }
    size_t step() const { return step_; }
    size_t page() const { return page_; }
    size_t page_count() const { return pages_.size(); }
    const TextPage& current_page() const;
    bool asking() const { return asking_; }
    // Porträt in bigports.spr je Sprecher. Vorbelegt mit den bekannten (Konstruktor); weitere kann die Logik setzen.
    void set_portrait(const std::string& speaker, int frame);

    static constexpr Rect kBox{20, 340, 600, 128};
    static constexpr Rect kText{86, 352, 522, 104};
    Rect yes_rect() const { return {kBox.right() - 96, kBox.bottom() - 34, 36, 30}; }
    Rect no_rect() const { return {kBox.right() - 52, kBox.bottom() - 34, 36, 30}; }

    // Rückt weiter; liefert, was die Spiellogik tun soll. Aktionen (BREAK) halten den Dialog nicht an, sie werden
    // gemeldet und der nächste Schritt folgt im nächsten Takt.
    DialogAction update(const UiInput& in);
    // Einen Schritt weiter wie ein Klick (für -dialog und Tests).
    DialogAction advance();
    DialogAction answer(bool yes);
    void draw(Surface& s) const;

private:
    void enter_step();

    const UiAssets& assets_;
    DialogScript script_;
    bool active_ = false;
    size_t step_ = 0;
    size_t page_ = 0;
    std::vector<TextPage> pages_;
    bool asking_ = false;
    bool pending_action_ = false;
    std::vector<std::pair<std::string, int>> portraits_;
};

}  // namespace silver::ui
