#pragma once

namespace silver {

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
