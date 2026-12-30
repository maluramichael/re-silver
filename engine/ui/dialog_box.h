#pragma once
#include <optional>
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "ui/font.h"
#include "ui/speaker_box.h"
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
// Name and portrait that take the place of those of the speaker (script function 265).
struct SpeakerLook {
    std::string name;   // empty: no name
    int portrait = -1;  // frame in bigports.spr, -1: the one of the speaker
};

struct DialogStep {
    enum Kind { Line, Action };
    Kind kind = Line;
    std::string name;     // Antwort- oder Aktionsname
    std::string speaker;  // Figur (DAVID, JANITOR, ...)
    TextColor color = TextColor::Grey;
    bool color_known = true;
    std::string text;  // Windows-1252 mit \f und \r
    char prompt = 0;   // '?', '+', '$' oder 0
    std::optional<SpeakerLook> look;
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
    std::string name;  // Aktion (BREAK1) oder Antwortname der Frage
    bool yes = false;  // bei Answer
};

// Dialogue window, page by page. The left button or space goes on (manual p. 15), a question shows yes and no.
//   Text:         a box beside the figure that speaks, filled with the colour of the speaker, portrait and name inside
//                 (silver.exe 0x4a2350, 0x4a2430, 0x4a2110). It stands still, only a rolling camera takes it along.
//   Speech only:  portrait and name at the top right (0x504a00).
//   No figure in the room for the speaker (own choice, the original drops the line): portrait at the top right and a
//                 dark field with the text at the bottom.
// Hinweise des Ereignisses SYSTEM (Übungskampf: "Halten Sie gleichzeitig die STRG- ...", Karte #3559) stehen im
// Original in einem dunkelblauen Kasten mit hellem, abgerundetem Rand oben über der Szene, ohne Porträt. Lage und
// Schrift beider Teile nach der Beschreibung des Originalbilds, Maße vermutet.
class DialogPanel {
public:
    explicit DialogPanel(const UiAssets& assets);

    void start(DialogScript script, const std::optional<SpeakerAnchor>& speaker = std::nullopt);
    // The camera moved the speaker of the current line: puts the box beside him again.
    void move_box(const SpeakerAnchor& speaker);
    bool active() const { return active_; }
    const DialogScript& script() const { return script_; }
    size_t step() const { return step_; }
    size_t page() const { return page_; }
    size_t page_count() const { return pages_.size(); }
    const TextPage& current_page() const;
    bool asking() const { return asking_; }

    // Field at the bottom for a speaker without a figure.
    static constexpr Rect kBox{20, 340, 600, 128};
    static constexpr Rect kText{36, 352, 568, 104};
    // Hinweiskasten oben und Porträt oben rechts.
    // Maße der Exe (0x4a2540): 515 breit, 121 hoch für fünf Zeilen zu 21, Text ab x 79 und 480 breit. Die Exe nimmt
    // ohne language.txt 96 (vier Zeilen), die deutschen Übungen brauchen fünf (welche Höhe zeigt, ist vermutet).
    static constexpr Rect kHint{64, 8, 515, 121};
    static constexpr Rect kHintText{79, 8, 480, 121};
    static constexpr int kHintLine = 21;
    static constexpr int kHintMaxLines = 12;  // andere Sprachen: der Kasten wächst, geblättert wird nie
    // Popup of a spoken line, top right (silver.exe 0x505360): lower while the end sequence runs.
    static constexpr int kPopupX = 608, kPopupY = 32, kPopupOutroY = 160;
    // Box of the current line, beside the speaker or kBox.
    const Rect& box() const { return place_.box; }
    Rect yes_rect() const;
    Rect no_rect() const;

    // Rückt weiter; liefert, was die Spiellogik tun soll. Aktionen (BREAK) halten den Dialog nicht an, sie werden
    // gemeldet und der nächste Schritt folgt im nächsten Takt.
    DialogAction update(const UiInput& in);
    // Einen Schritt weiter wie ein Klick (für -dialog und Tests).
    DialogAction advance();
    DialogAction answer(bool yes);
    // Subtitles::Hide: nur Porträt und Name (Untertitel aus). Hinweise zeigen immer ihren Kasten.
    enum class Subtitles { Show, Hide };
    void draw(Surface& s, Subtitles subtitles = Subtitles::Show, int popup_y = kPopupY) const;
    // Ist das Ereignis ein Hinweis (SYSTEM)?
    bool is_hint() const;
    // Name unter dem Porträt: der Text aus global.eng zum Sprecher (GRANDAD: Großvater), sonst der Name der ENG, in
    // Versalien (ß bleibt wie im Original, smalfont hat das Zeichen; Tabelle 0x6c87f0).
    std::string display_name(const std::string& speaker) const;

private:
    std::string shown_name(const DialogStep& st) const;
    void enter_step();
    void place_box(const SpeakerAnchor& speaker, char prompt);
    void draw_popup(Surface& s, const DialogStep& st, int y) const;
    void draw_speaker_box(Surface& s, const DialogStep& st) const;
    void draw_bottom_field(Surface& s, const DialogStep& st) const;
    void draw_answers(Surface& s) const;
    int answer_x(int from_right) const;

    const UiAssets& assets_;
    Font hint_font_;  // systfont mit 1 Pixel Abstand und Leerzeichen 11+1 wie die Exe (0x49ee00)
    Font box_font_;   // font.spr with the same spacing
    int box_line_ = 0;
    std::optional<SpeakerAnchor> speaker_;
    SpeakerBox place_{kBox};
    Rect box_text_;  // text inside the box beside the speaker, seen from its corner
    DialogScript script_;
    bool active_ = false;
    size_t step_ = 0;
    size_t page_ = 0;
    std::vector<TextPage> pages_;
    bool asking_ = false;
    bool pending_action_ = false;
};

}  // namespace silver::ui
