#pragma once
#include <memory>
#include <string>
#include <vector>
#include "game/key_bindings.h"

namespace silver {

class GameData;
class SoundOutput;
class Surface;
namespace mods {
class ModSet;
}
namespace coop {
class Guest;
class Host;
}  // namespace coop
namespace game {
class GameSession;
class ItemSystem;
struct InputFrame;
}  // namespace game

// Womit ein Spiel beginnt. Alles außer dem leeren Zustand sind Entwicklerschalter (app/game_shell.h).
struct GameStart {
    std::string load;                  // -load datei.sav: Spielstand oder Schnappschuss statt Raum oder neuem Spiel
    std::string room;                  // -game gebiet/raum; leer: neues Spiel
    int arrive = -1;                   // -arrive: Ankunft durch diesen Ausgang
    int state = 0;                     // -state: room_state des Startraums
    std::vector<std::string> heroes;   // -hero kennung: Gefährten
    std::vector<std::string> enemies;  // -enemy name:x,z
    std::vector<std::string> items;    // Paare (Schalter, Wert): -item, -equip, -gold, -drop (app/game_items_ui.h)
    std::vector<int> orbs;             // -orbs, -orb-level (docs/module-magie.md)
    int orb_level = 1;
};

// Das Spiel ohne Fenster und Schleife: Session, Darstellung, HUD, Eingabe und Tonanbindung. Die Schleife in
// app/game_shell.cpp ruft je Logiktakt (oder je Bild mit den fälligen Takten) update() und zum Zeigen draw().
class GameView {
public:
    GameView(const GameData& data, SoundOutput* sound);  // sound darf nullptr sein (stumm)
    ~GameView();
    GameView(const GameView&) = delete;
    GameView& operator=(const GameView&) = delete;

    game::GameSession& session();
    game::ItemSystem& items();
    // Spielstand laden, Sprung in einen Raum oder neues Spiel mit Startausrüstung, dazu die Beigaben aus `start`.
    void start(const GameStart& start);
    // Zustand aus einem Spielstand (save_session). Wirft, dann ist die Session unverändert.
    void load(const std::vector<uint8_t>& state);
    // Co-op (docs/coop.md): this view plays for the guests of host, or shows what the host of guest plays. Both
    // nullptr: alone. They have to outlive the view or be taken away again.
    void set_coop(coop::Host* host, coop::Guest* guest);
    // Once per step in every state of the shell, also in menus and movies. running: the game goes on.
    void exchange(bool running);
    // Eingabe an Porträts und Eingabeschema, dann `ticks` Logiktakte.
    void update(const game::InputFrame& in, int ticks);
    // After update: the game wants the pointer at x, y of the output picture (ring menu opened near an edge). Once.
    bool take_pointer(int output_w, int& x, int& y);
    // Für das Schaufenster (app/showcase.cpp), wo der Routenfahrer statt update() die Takte macht: Darstellung nach
    // jedem Takt nachführen (Raumanimationen, Dialogfenster), und sie vor dem Laden eines Stands neu aufbauen.
    void follow();
    void reset_view();
    // Breite der Spielansicht (Höhe 480) im Breitbild bis max_w: 640 ohne Raum, bei schmalem Raum und solange
    // Inventar, Handel oder Weltkarte das Bild füllen. update und draw richten sich nach InputFrame::output_w bzw. der
    // Breite des Bildes, die Logik tickt unverändert mit 640.
    int play_width(int max_w) const;
    // Raum und Figuren, mit HUD und Mauszeiger, wenn `overlay`.
    void draw(Surface& s, const game::InputFrame& in, bool overlay = true);
    // Wie draw mit Oberfläche, aber im Breitbild (game/wide_camera.h) und in der Größe von hd (16:9): Hintergrund
    // vergrößert, Figuren in voller Auflösung, Effekte und Oberfläche darüber. Die Logik merkt
    // nichts davon. Gibt die Breite des Ausschnitts zurück (640 = kleiner Raum), 0 ohne Raum.
    int draw_hd(Surface& hd, const game::InputFrame& in);
    // Spielansicht mit Oberfläche wie draw, aber die Szene in `factor`-facher Auflösung: hd ist factor mal so breit
    // und hoch wie die Spielansicht (play_width x 480). Hintergrund vergrößert (ganzzahlig), Figuren, Schatten und
    // Ringe in voller Auflösung gerastert, Effekte, Oberfläche und Zeiger darüber vergrößert. Settings::sharp.
    void draw_sharp(Surface& hd, int factor, const game::InputFrame& in);
    void set_energy_bars(bool always) { energy_always_ = always; }
    void set_menu_auto_close(bool on);  // ring menu closes after an item was used
    // Einstellung Dialog (Settings::Dialogue::subtitles() und speech()): wirkt auf die Dialoge der Session und auf das
    // Dialogfenster, auch nach Laden und neuem Spiel.
    void set_dialogue(bool subtitles, bool speech);
    // Steuerschema (Settings::controls, docs/module-ablauf.md): klassisch (ClassicInput, Magie mit Strg plus Klick und
    // F1 bis F3) oder modern (ModernInput: W/A/S/D, Aktionstasten; Magie 1 bis 8, Q, E). magic_modern (-magic-modern):
    // nur die Magie modern.
    void set_modern_controls(bool modern, bool magic_modern = false);
    // Belegung der wählbaren Tasten (Optionen > Tastatur konfigurieren).
    void set_key_bindings(const game::KeyBindings& keys);
    // Autopilot (app/game_combat.h, -combat-bot): spielt David durch den Übungskampf.
    void set_combat_bot(bool on);
    // Durchklicken (game/autopilot.h, -autopilot): Dialoge, Fragen, Gefährtenwahl, Händler, Weltkarte. Filme
    // überspringt die Schleife.
    void set_autopilot(bool on);
    // Ton zum Takt (game/game_audio.h): Zeitraffer-Faktor; läuft die Logik gerade? (false: Menü; Karte zählt selbst)
    void set_speed(int speed);
    void set_running(bool running);
    // Alle Helden tot (CombatSystem::party_dead) und die Todesanimation gezeigt (2 s, eigene Wahl): Game Over.
    bool party_dead() const;
    bool trade_open() const;  // Esc closes the trade window then, not the game or its menu
    // Zeilen für silver.log am Ende eines Laufs: Lage, Kampf, bediente und fehlende Skriptfunktionen.
    void log_summary() const;
    // Lua-Mods (engine/mods, docs/modding.md): hat einer der aktiven Mods ein Skript, laufen dessen Ereignisse an
    // dieser Sitzung (nach jedem Takt, Tasten vor den Takten) und seine Texte erscheinen im Spielbild. Ohne Aufruf oder
    // ohne Skripte bleibt alles wie ohne Mods. Vor start() oder load() rufen; menu_key ist die Taste des internen
    // Menüs.
    void use_mods(std::shared_ptr<const mods::ModSet> set, int menu_key);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool energy_always_ = true;
    bool subtitles_ = true, speech_ = true;
};

}  // namespace silver
