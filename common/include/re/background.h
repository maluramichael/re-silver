// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// Hintergrundmodus für Testläufe, während jemand am Rechner arbeitet oder spielt (HANDBUCH.md Abschnitt 18).
// Ein: Umgebungsvariable <SPIEL>_BACKGROUND (jeder Wert außer leer und "0"). Im Projekt:
//   inline bool background_mode() { return re::background_mode("SPIEL_BACKGROUND"); }
// Wirkung, überall wo die Engine sonst Vordergrund nähme: Fenster ohne Aktivierung außerhalb aller Bildschirme
// (kBackgroundPos, dazu HWND_BOTTOM) oder minimiert, kein Vollbild, Alt+Enter wirkungslos, Maus nie einfangen, kein
// Ton, keine MessageBox, ini weder lesen noch schreiben.
#pragma once
#include <cstdlib>
#include <cstring>

namespace re {

// "Hinten" allein reicht nicht: auf freiem Desktop oder zweitem Monitor ist das Fenster voll sichtbar. x und y so
// setzen (SetWindowPos ohne SWP_NOMOVE); Test: MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) == nullptr.
constexpr int kBackgroundPos = -32000;

inline bool background_mode(const char* env_name) {
    const char* v = std::getenv(env_name);
    return v && *v && std::strcmp(v, "0") != 0;
}

}  // namespace re
