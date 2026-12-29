#pragma once
#include <deque>
#include <string>
#include <vector>

namespace silver::game {

class GameSession;

// Spielablauf als Zustandsmaschine ohne Fenster (docs/module-ablauf.md). Die Ansicht (app/game_shell) meldet
// Ereignisse (Film zu Ende, Menüauswahl, Esc, Gruppe tot) und führt die Aufträge aus, die die Maschine stellt
// (Film spielen, neues Spiel, Stand laden, Spiel beenden). So lassen sich alle Übergänge ohne Fenster prüfen
// (tests/test_shell.cpp).
//
// Start (vermutet, das Original wurde nicht beobachtet): Firmenlogo intro/info.avi (640x480, 7,4 s, belegt am
// Bild: Infogrames-Logo), Intro intro/intro.avi (436 s, Geschichte mit dem Chronisten), Titel intro/silver2.smk
// (101 Bilder, Silver-Schriftzug, belegt am Bild), dann Hauptmenü auf levels/menu.raw. Keines dieser drei nennt ein
// Raumskript (belegt: Suche über alle .sct), sie gehören also zur Exe.
//
// Ende (belegt an der GOG-Exe 1.23): outro/e_onship spielt out2.avi und outcomp.avi, dann end_game (38, 0x49b5f0).
// Das schwärzt den Schirm und führt in den Abspann-Bildschirm (Zustand 14, ui::Credits), danach ins Hauptmenü.
// intro/outroa.smk (dieselben Szenen wie out2.avi) nennt weder die Exe noch ein Skript, es wird nicht gespielt.
class ShellFlow {
public:
    enum class State {
        Movie,        // Film läuft (movie()), Esc/Klick überspringt
        MainMenu,     // Titelbild mit START, LOAD, OPTIONS, QUIT (ui::MainMenu)
        MainLoad,     // Laden aus dem Hauptmenü
        MainOptions,  // Optionen aus dem Hauptmenü
        Playing,      // Spiel läuft
        GameMenu,     // Esc im Spiel: Spiel angehalten, Menü darüber
        GameSave,     // Speichern-Seite (aus dem Spielmenü oder beim Chronisten)
        GameLoad,     // Laden-Seite im Spiel
        GameOptions,  // Optionen im Spiel
        MainCoop,     // co-op page of the main menu: host or join (ui::CoopPage)
        GameCoop,     // co-op page of the game menu: open the running game
        GameOver,     // Gruppe tot (CombatSystem::party_dead über GameView::party_dead): Laden, Hauptmenü, Beenden
        Credits,      // Abspann-Bildschirm nach dem Spielende
        Quit,         // Programm beenden
    };

    struct Request {
        // GameMovieDone: ein Film aus einem Raumskript ist zu Ende oder übersprungen, die Ansicht ruft
        // GameSession::finish_movie() (docs/module-handlung.md).
        enum class Kind { PlayMovie, NewGame, LoadGame, JoinGame, EndGame, Quit, GameMovieDone };
        Kind kind;
        int slot = -1;      // LoadGame
        std::string movie;  // PlayMovie
    };

    // Filme beim Start (relativ zu silver/), mit und ohne Intro (Einstellung skip_intro, ohne: mit Intro).
    static std::vector<std::string> startup_movies(bool with_intro);

    State state() const { return state_; }
    // Film des Zustands Movie, sonst leer.
    const std::string& movie() const { return movie_; }
    // Ein Spiel ist geladen (Playing und alle Spielmenüs, GameOver).
    bool in_game() const { return in_game_; }
    // Spiellogik läuft nur in Playing.
    bool game_running() const { return state_ == State::Playing; }
    // Aufträge seit dem letzten Abholen, in Reihenfolge.
    std::vector<Request> take_requests();

    // ---- Ereignisse ----
    void start(bool with_intro);  // Programmstart
    void movie_finished();        // Film zu Ende oder übersprungen
    void escape();                // Esc (oder rechte Taste in Menüs): eine Ebene zurück
    void new_game();              // MainMenu: START
    void open_load();             // MainMenu/GameMenu/GameOver: LOAD
    void open_options();          // MainMenu/GameMenu: OPTIONS
    void open_coop();             // MainMenu/GameMenu: co-op page
    void join_game();             // MainCoop: the host has let us in
    void host_gone();             // guest: the game is over, wherever he is, back to the co-op page
    void open_save();             // GameMenu: SAVE (nur wenn save_allowed)
    void open_chronicler_save();  // Playing: der Chronist bietet Speichern an (Handbuch S. 4), zurück ins Spiel
    void load(int slot);          // Laden-Seite: Stand gewählt
    void load_failed();           // Laden ging schief: zurück auf die Laden-Seite (Meldung zeigt die Ansicht)
    void saved();                 // Speichern fertig
    void back();                  // Seite verlassen (wie escape, aber nie ins Spiel aus dem Spielmenü)
    void resume();                // GameMenu: CONTINUE
    void main_menu();             // GameMenu/GameOver: MAIN
    void quit();                  // QUIT bestätigt
    void party_defeated();        // Playing: alle Helden tot
    void game_completed();        // Playing: Spielende erreicht (end_game, 38): Abspann-Bildschirm
    void credits_finished();      // Abspann zu Ende oder abgebrochen: Hauptmenü
    void jumped();                // teleporter: from anywhere into the game, running movies are dropped
    // Playing: ein Raumskript spielt einen Film (203, 204, MovieSink). Zustand Movie, danach zurück ins Spiel mit
    // dem Auftrag GameMovieDone; Esc oder Klick überspringt wie bei den anderen Filmen.
    void play_game_movie(const std::string& movie);

    void set_save_allowed(bool on) { save_allowed_ = on; }
    bool save_allowed() const { return save_allowed_; }

private:
    void play_next_movie();
    void go(State s) { state_ = s; }
    void request(Request::Kind k, int slot = -1, const std::string& movie = std::string());

    State state_ = State::MainMenu;
    std::deque<std::string> movies_;
    std::string movie_;
    State after_movies_ = State::MainMenu;
    bool in_game_ = false;
    bool save_from_chronicler_ = false;
    bool game_movie_ = false;              // der laufende Film kommt aus einem Raumskript
    State load_return_ = State::MainMenu;  // wohin "zurück" von der Laden-Seite führt
    bool save_allowed_ = true;
    std::vector<Request> requests_;
};

const char* state_name(ShellFlow::State s);

// Alle Helden der Gruppe tot (Actor::dead) oder ohne Lebenspunkte; Rückfall neben CombatSystem::party_dead.
bool party_defeated(const GameSession& s);

}  // namespace silver::game
