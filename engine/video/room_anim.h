#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/script.h"

namespace silver {

// Lage der Raumanimationen (SMK im Raumordner) im Hintergrund. Quelle: die Raumskripte setzen vor dem Aufruf der
// Spielfunktion 160 die Spielvariablen 22 und 23 (Operand 0 2 0 22 4); der Katalog in silver-reversing-sct
// (docs/catalog/functions.md, gamevars.md, nur gelesen) nennt sie play_2d_anim(Name, Wiederholen, 1, Merker) und
// SMACKER_X, SMACKER_Y, zählt die Spielvariablen aber ab 1 (dort 23 und 24; eigener Befund).
// Belegt (tests/test_video.cpp, alle 413 Aufrufe): mit diesen Werten als linke obere Ecke in Hintergrundpixeln
// liegen die Bilder ganz im Hintergrund, gleichen ihm im Mittel an 86 % der Pixel, und bei 395 ist genau diese
// Lage die beste. 369 haben die Palette ihres Raums. docs/module-video.md.

constexpr uint32_t kScriptFnPlay2dAnim = 160;
constexpr uint32_t kGameVarSmackerX = 22;
constexpr uint32_t kGameVarSmackerY = 23;

struct RoomAnimPlacement {
    std::string name;     // Dateiname ohne Endung, wie im Skript (z. B. "boilbelt")
    int x = 0, y = 0;     // SMACKER_X/Y beim Aufruf, -1 wenn im Skript davor nicht gesetzt
    int32_t repeat = 0;   // zweites Argument (laut Katalog "on_repeat"), -1 wenn kein Zahlwert
    uint32_t script = 0;  // Nummer des Skripts mit dem Aufruf
};

// Alle Aufrufe von play_2d_anim mit Namen aus dem Datenabschnitt, in Codereihenfolge. SMACKER_X/Y werden je
// Skript in Lesereihenfolge verfolgt (nur einfache Zuweisungen einer Zahl); Verzweigungen werden nicht ausgewertet.
std::vector<RoomAnimPlacement> find_room_anims(const ScriptFile& script);

}  // namespace silver
