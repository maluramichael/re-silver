#pragma once

namespace silver {

// Ansichten der Oberfläche (Meilenstein 5, docs/module-oberflaeche.md). Eigene Befehlszeile:
//   silver.exe [-data <dir>] -menu [-menu-page main|load|options|prefs|sound|quit]
//   silver.exe [-data <dir>] -ui-demo [-ui-page hud|pie|orbs|backpack|inventar|map]
//   silver.exe [-data <dir>] -dialog gebiet/raum[:ereignis[:auslöser[:thema]]] [-ui-steps n]
//   silver.exe [-data <dir>] -font <name oder sprites/x.spr>
//   silver.exe [-data <dir>] -map
// dazu wie sonst -scale n, -quit s, -shot datei.bmp, -shot-at s und -mouse x,y (Mauszeiger für Bildbelege).
// Tasten: Bild auf/ab blättert in -ui-demo durch die Seiten und in -font durch die Schriften, Esc beendet.
bool ui_view_requested();
int run_ui_view();

}  // namespace silver
