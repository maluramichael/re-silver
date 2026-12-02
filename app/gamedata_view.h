#pragma once

namespace silver {

// Ansicht der Spieldaten (docs/module-spieldaten.md). Eigene Befehlszeile:
//   silver.exe [-data <dir>] -gamedata [all|figur|items|spells|enemies|<figurenname>] [-gamedata-anim-s n]
// Schreibt die Übersicht ins Log (silver.log). Mit einem Figurennamen (z. B. david) zeigt das Fenster die Figur und
// spielt alle Animationen ihrer AnimationSet nacheinander (je n Sekunden, Standard 2; Name und Aktion oben links),
// mit "items" die Symboltafel aller Gegenstände (Symbol, Nummer, Name). Dazu wie sonst -scale n, -quit s,
// -shot datei.bmp, -shot-at s; -shot mit "%d" im Namen schreibt je Animation ein Bild.
bool gamedata_view_requested();
int run_gamedata_view();

}  // namespace silver
