#pragma once
#include <memory>

namespace silver {

class AudioDevice;
class GameData;
class Surface;
namespace game {
class GameSession;
struct InputFrame;
}  // namespace game

// Eingebettetes Spiel für den Spielablauf (app/game_shell.h): dieselbe Darstellung, HUD, Eingabe und Tonanbindung wie
// -game, aber ohne eigenes Fenster und ohne eigene Schleife. Der Ablauf ruft je Bild update() (nur wenn das Spiel
// läuft) und draw().
class GameView {
public:
    GameView(const GameData& data, AudioDevice* audio);  // audio darf nullptr sein (stumm)
    ~GameView();
    GameView(const GameView&) = delete;
    GameView& operator=(const GameView&) = delete;

    game::GameSession& session();
    // Neues Spiel mit Startausrüstung (Gegenstände) und Startraum.
    void new_game();
    // Eingabe an Porträts und Eingabeschema, dann `ticks` Logiktakte.
    void update(const game::InputFrame& in, int ticks);
    // Raum und Figuren, mit HUD und Mauszeiger, wenn `overlay`.
    void draw(Surface& s, const game::InputFrame& in, bool overlay);
    // Nach dem Laden eines Spielstands: Darstellung neu aufbauen (Raumanimationen, Hintergrund).
    void reset_renderer();
    void set_energy_bars(bool always) { energy_always_ = always; }
    // Steuerschema aus den Einstellungen (Settings::controls, docs/module-ablauf.md): klassisch (ClassicInput, Magie
    // mit Strg plus Klick und F1 bis F3) oder modern (ModernInput: W/A/S/D, Aktionstasten; Magie 1 bis 8, Q, E).
    void set_modern_controls(bool modern);
    // Autopilot (app/game_combat.h, -combat-bot): spielt David durch den Übungskampf, für Bildbelege im Spielablauf.
    void set_combat_bot(bool on);
    // Alle Helden tot (CombatSystem::party_dead) und die Todesanimation gezeigt (2 s, eigene Wahl): Game Over.
    bool party_dead() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool energy_always_ = true;
};

// Spiel (Meilenstein 4, Grundgerüst Meilenstein 8; docs/module-spiel.md). Eigene Befehlszeile:
//   silver.exe [-data <dir>] -game [gebiet/raum] [-arrive n] [-hero kennung ...] [-input "skript"]
//              [-scale n] [-quit s] [-shot datei.bmp] [-shot-at s] [-mute]
// Ohne Raum: neues Spiel (verdante/davhouse). -hero nimmt Gefährten in die Gruppe ("hbeth"). -input spielt eine
// Eingabefolge ab (Koordinaten in 640x480, Zeit in Logiktakten zu 1/20 s), damit Läufe ohne Hand reproduzierbar
// sind: "wait,1;click,320,300;wait,3;shot,a.bmp;dclick,100,200;move,500,100;key,2;key,tab;rclick,10,10;quit".
// Tasten: Esc beendet, 1 bis 3, Tab, ' wie im Handbuch (game/input.h).
// Kampf (docs/module-kampf.md): -controls classic|modern; im Eingabeskript zusätzlich "down,x,y" / "up" (linke Taste
// halten und loslassen), "drag,x,y" (Maus mit gehaltener Taste), "rdown,x,y" / "rup", "ctrl,1|0", "shift,1|0",
// "hold,w" / "release,w" (Taste halten, modernes Schema). -combat-bot spielt David selbst (Übungskampf, Bildbelege).
bool game_requested();
int run_game_app();

}  // namespace silver
