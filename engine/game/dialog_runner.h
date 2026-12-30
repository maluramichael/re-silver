#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "game/dialog_codes.h"
#include "ui/dialog_box.h"

namespace silver::game {

class GameSession;
class SaveAccess;
struct Actor;

// Dialoge im Spiel (docs/module-dialoge.md): Zustand und Ablauf in der Logik, ohne Fenster und ohne Uhr. Die
// Darstellung (app/game_dialog) liest den Zustand und schickt Befehle (Command::DialogNext usw.) zurück, die Logik
// bekommt nichts von ihr, was ihren Ablauf bestimmt (Koop: der Gastgeber blättert, docs/xp-build.md).
//
// Ablauf nach den Skripten (Belege im Doku-Abschnitt "Skriptseite"):
//   - start_dialog (75) startet ein Ereignis der ENG des Raums (sonst global.eng) mit Auslöser; das Eingabesystem
//     wird 4, solange der Dialog läuft (boilintr, burntedg, tavern01 warten auf get_input_sys() != 4), danach der
//     Wert von vorher.
//   - BREAKn hält den Dialog an: Eingabesystem wieder wie vorher, Funktion 109 liefert n, bis resume_conversation
//     (223) weitermacht (boilintr: BREAK1, Hauswart gibt den Schlüssel, dann 223).
//   - Fragen (Antwortname mit '?') enden mit Ja/Nein; Funktion 74 liefert 1 (ja) oder 0 (nein), sonst -1, 219 setzt
//     zurück (dockside, cld_rd_3, h_camptp: switch(74) case 1/case 0, danach 219).
//   - Klick auf eine Figur: Ereignis aus Kürzel des primären Helden und Kürzel der Figur ("DVDMAY"), Auslöser der
//     Figur (268) oder des Raums (264, sonst "NULL"); Thema nach 269/110. Spielvariable clicked_character = Figur
//     (Funktion 295 fragt sie ab).
//   - Skript 1 läuft während des Dialogs weiter (es muss die Pausen an BREAKn sehen und 223 rufen).
enum class DialogPhase : uint8_t {
    None,          // kein Dialog
    Line,          // eine Antwort wird gezeigt (und gesprochen)
    Break,         // an BREAKn angehalten, wartet auf resume_conversation
    Question,      // '?': wartet auf Ja/Nein
    ChooseHeroes,  // '+': Gefährtenwahl (Handbuch S. 15)
    Trade,         // '$': Händler (Handbuch S. 16), Platzhalter bis zu den Gegenständen
};

const char* phase_name(DialogPhase p);

class DialogRunner {
public:
    // Pause nach einer gesprochenen Zeile, bevor die nächste kommt (eigene Wahl, 0,3 s). Vor INTERUPT keine Pause.
    static constexpr int kPauseTicks = 6;
    // Klick auf eine Figur: weiter weg geht der Held erst hin (eigene Wahl, etwa eine Körperlänge).
    static constexpr float kTalkDistance = 260.0f;
    // Kennungen für die Sprache (AudioSink::play_speech), getrennt von den Kennungen der Raumgeräusche.
    static constexpr int32_t kSpeechBase = 0x00e80000;

    explicit DialogRunner(GameSession& s);
    ~DialogRunner();

    void reset();
    // Raum betreten: ENG des Raums laden, Auslöser und Themenwahl zurücksetzen, laufenden Dialog beenden.
    void enter_room(const std::string& room);

    // ---- Skriptseite ----
    bool start(const std::string& event, const std::string& trigger);                      // 75
    void script_start(const std::string& event, const std::string& trigger);               // 75 from a room script
    int32_t script_break();                                                                // 109
    int32_t load_next(const std::string& event, const std::string& trigger);               // 110
    void load_by_number(const std::string& event, const std::string& trigger, int32_t n);  // 269
    void resume();                                                                         // 223
    void abort();                                                                          // 210
    void set_room_trigger(const std::string& trigger);                                     // 264
    void set_char_trigger(int32_t actor, const std::string& trigger);                      // 268, leer = Raum
    void set_name_override(int32_t actor, int32_t index);                                  // 265, -1 = no name
    int32_t break_number() const { return break_; }                                        // 109
    int32_t answer() const { return answer_; }                                             // 74
    void clear_answer() { answer_ = -1; }                                                  // 219
    // set_input_system (273) während eines laufenden Dialogs: gilt erst nach dem Dialog.
    void set_saved_input(int32_t v) { saved_input_ = v; }

    // ---- Spielerseite ----
    // Ereignis, das ein Klick auf die Figur startet (leer, wenn es keins gibt), mit Auslöser.
    std::string talk_event(int32_t actor, std::string* trigger = nullptr) const;
    bool can_talk(int32_t actor) const;
    void talk(int32_t actor);  // Command::Talk: hingehen, dann sprechen
    void cancel_talk() { pending_talk_ = 0; }
    void next();  // Command::DialogNext: Zeile überspringen
    void answer_question(bool yes);
    void choose_heroes(const std::vector<int32_t>& heroes);
    void close_trade();
    // Weiterschalten am Ende der Sprache (Standard). Aus: nur per Klick (wie Optionen "nur Text", vermutet).
    void set_auto_advance(bool on) { auto_advance_ = on; }
    // Einstellung Dialog (Settings::Dialogue): ohne Sprache wird keine Stimme gespielt und die Zeile hat keine
    // Sprechdauer (Seiten und Weiterschalten nur per Klick). Gilt ab der nächsten Zeile.
    void set_speech_enabled(bool on) { speech_enabled_ = on; }
    bool speech_enabled() const { return speech_enabled_; }

    void tick();

    // ---- Zustand für Darstellung und Tests ----
    DialogPhase phase() const { return phase_; }
    bool active() const { return phase_ != DialogPhase::None; }
    // Spielereingabe gesperrt (Eingabesystem 4): Dialog läuft, steht nicht an einem BREAK und ist kein Hinweis.
    bool blocks_input() const { return phase_ != DialogPhase::None && phase_ != DialogPhase::Break && !hint(); }
    // Hinweis (Ereignis SYSTEM, die Übungen in davhouse): steht oben, sperrt nichts und lässt sich nicht
    // wegklicken; das Skript räumt ihn mit 210 weg (Karte #3559, Exe 0x49d489 und 0x4a07d0).
    bool hint() const;
    const ui::DialogScript& script() const { return script_; }
    size_t step() const { return step_; }
    const ui::DialogStep* line() const;  // aktuelle Antwort, sonst nullptr
    const std::string& speech_path() const { return speech_path_; }
    int32_t speech_ticks() const { return speech_ticks_; }
    int64_t line_start() const { return line_start_; }
    uint32_t serial() const { return serial_; }  // wächst bei jedem Wechsel von Zeile oder Phase
    const std::vector<int32_t>& hero_candidates() const { return candidates_; }
    int32_t partner() const { return partner_; }
    int32_t pending_talk() const { return pending_talk_; }
    const std::string& room_trigger() const { return room_trigger_; }
    const DialogCodes& codes() const { return codes_; }
    // Name and portrait from 265 for this figure, nullptr without a call. An empty name is not drawn.
    const NameOverride* name_override(int32_t actor) const;
    // Alle Zeilen, die bisher gezeigt wurden (Antwortname), und alle Pausen (BREAKn) - für Protokoll und Tests.
    const std::vector<std::string>& history() const { return history_; }
    uint64_t hash() const;

    // Ereignis in einer ENG suchen (Name und Auslöser ohne Groß-/Kleinschreibung, Leerzeichen am Rand zählen nicht).
    static const DialogEvent* find_event(const Dialog& d, const std::string& event, const std::string& trigger);
    // Dauer einer WAV in Takten (aus dem Dateikopf, 0 wenn sie fehlt).
    int32_t speech_duration(const std::string& rel_path);

private:
    friend class SaveAccess;  // game/savegame.cpp: Auslöser, Themen, Antwort und Zähler gehören zum Spielstand

    struct Source {
        std::string folder;  // "gno/boilintr", "global/global"
        Dialog dialog;
        bool loaded = false;
    };

    const Source* source_for(const std::string& event, const std::string& trigger) const;
    std::string key(const std::string& event, const std::string& trigger) const;
    void enter_step();
    void finish_line();
    void finish();
    void stop_speech();
    void begin_talk();
    std::string code_of(const Actor& a) const;

    GameSession& s_;
    DialogCodes codes_;
    Source room_, global_;
    std::map<std::string, int32_t> topics_;         // "EREIGNIS:AUSLÖSER" -> Thema
    std::map<int32_t, std::string> char_triggers_;  // Figur -> Auslöser (268)
    std::map<int32_t, int32_t> name_overrides_;     // figure -> entry of codes_.overrides or -1 (265)
    std::string room_trigger_ = "NULL";             // 264
    std::map<std::string, int32_t> durations_;

    DialogPhase phase_ = DialogPhase::None;
    ui::DialogScript script_;
    std::string folder_;  // Ordner der ENG des laufenden Dialogs (Sprachdateien)
    int32_t topic_ = 0;   // number of the topic in script_
    size_t step_ = 0;
    int32_t break_ = 0;
    bool missed_ = false;  // script_start found no event
    int32_t answer_ = -1;
    int32_t saved_input_ = 1;
    int64_t line_start_ = 0;
    std::string speech_path_;
    int32_t speech_ticks_ = 0;
    int32_t speech_handle_ = 0;
    int32_t next_speech_ = 1;
    uint32_t serial_ = 0;
    std::vector<int32_t> candidates_;
    int32_t partner_ = 0;
    int32_t pending_talk_ = 0;
    bool auto_advance_ = true;
    bool speech_enabled_ = true;
    std::vector<std::string> history_;
};

}  // namespace silver::game
