#pragma once
#include <string>

namespace silver {

// Das Spiel mit Fenster: die eine Schleife für Spielablauf und -game (docs/module-ablauf.md). Spielablauf
// (Meilenstein 8): Firmenlogo, Intro, Titel, Hauptmenü, Spiel, Spielmenü mit Speichern, Laden und Optionen, Gruppe
// besiegt, Abspann; Zustände in engine/game/shell_flow.h, Spielstände in engine/game/savegame.h, Einstellungen in
// engine/game/settings.h (silver.ini neben der Exe).
//
//   silver.exe [-data <dir>] [-shell | -game [gebiet/raum]] [Schalter]
//
// -shell (Vorgabe, solange keine Ansicht verlangt ist, platform/start_mode.h): Spielablauf mit Menüs. -game
// (Entwicklerstart): sofort im Spiel, ohne Menüs und silver.ini, Esc beendet; ohne Raum ein neues Spiel.
//   -skipintro (-no-intro) | -playintro   Startfilme, überstimmt silver.ini
//   -saves <ordner>  -ini <datei>  -mute  -scale n  -controls classic|modern  -combat-bot
//   -autopilot                            Filme, Dialoge, Fragen, Gefährtenwahl durchklicken (keine Rätsel)
//   -autopilot-seed n                     Startwert des Zufalls (Vorgabe 1), für -autopilot und -showcase
//   -coop-host | -coop-join adresse       Koop ohne Menüs: Spiel öffnen bzw. beitreten (docs/coop.md)
//   -input "folge" | -input @datei        Eingabefolge in Logiktakten (engine/game/input_script.h)
//   -quit s  -shot datei.bmp  -shot-at s  Ende und Bild nach der Uhr
//   -quit-tick n  -shot-tick n            Ende und Bild nach Logiktakt n (mit -shot datei.bmp)
//   -speed n  -headless                   Zeitraffer: n Takte je Bild bzw. ohne Warten, Zeichnen und Ton
//   -load datei.sav                       direkt in diesen Stand (wie -game)
//   -snapshot datei.sav [-snapshot-tick n]  Stand nach Takt n, ohne ihn am Ende (game/snapshots.h)
//   -snapshot-dir ordner                  ein Stand je Raumwechsel
// Startzustand (GameStart in app/game_view.h): -arrive n  -state n  -hero kennung  -enemy name:x,z  -item n
// -equip n  -gold n  -drop n  -orbs all|0,1  -orb-level n  -magic-modern
// Spielordner ohne -data.
std::string default_data_dir();
bool game_requested();
int run_game();

}  // namespace silver
