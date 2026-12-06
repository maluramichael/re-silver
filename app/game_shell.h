#pragma once

namespace silver {

// Spielablauf (Meilenstein 8, docs/module-ablauf.md): Firmenlogo, Intro, Titel, Hauptmenü, Spiel, Spielmenü mit
// Speichern, Laden und Optionen, Gruppe besiegt, Abspann. Zustände in engine/game/shell_flow.h, Spielstände in
// engine/game/savegame.h, Einstellungen in engine/game/settings.h (silver.ini neben der Exe).
//
//   silver.exe [-data <dir>] -shell [-skipintro|-playintro] [-saves <ordner>] [-ini <datei>] [-mute] [-scale n]
//              [-input "skript"] [-quit s] [-shot datei.bmp] [-shot-at s] [-controls classic|modern] [-combat-bot]
//
// Später der Standardstart ohne Optionen. -input spielt eine Eingabefolge ab, ein Bild = 1/20 s, ein Logiktakt je
// Bild im Spiel: wait,s; click,x,y (drücken, im nächsten Bild loslassen); dclick,x,y; rclick,x,y; move,x,y;
// key,esc|return|space|tab|back|del|up|down|<zeichen>; type,text; shot,datei.bmp; die (Gruppe besiegt);
// end (Spielende, Abspann); chronicler (Speichern beim Chronisten); quit. -controls überschreibt "steuerung" aus
// silver.ini, -combat-bot lässt den Autopiloten David spielen (app/game_combat.h, Übungskampf in davhouse).
bool shell_requested();
int run_game_shell();

}  // namespace silver
