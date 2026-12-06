#pragma once
// Logik des Launchers ohne Fenster (launcher/launcher.cpp), damit silver_test sie prüft (tests/test_launcher.cpp):
// aus den Einstellungen im Launcher wird die Kommandozeile für re-silver.exe. Die Spieleinstellungen selbst (Anzeige,
// Ton, Steuerung, Intro) liegen in silver.ini (engine/game/settings.h), der Launcher schreibt sie dort hinein; hier
// stehen nur die Startschalter, die nicht in die ini gehören (Entwickler, Startraum, Spielordner).
#include <string>

namespace silver::launcher {

struct Prefs {
    std::wstring game_dir;   // -data
    std::wstring room;       // Startraum "gebiet/raum": -game statt des Spielablaufs (-shell)
    bool background = false; // -background: unsichtbar, ohne Fokus und Ton, ini wird nicht gelesen oder geschrieben
    bool mute = false;       // -mute
    bool combat_bot = false; // -combat-bot (Autopilot im Kampf, nur mit -shell)
    bool skip_intro = false; // -skipintro
    bool play_intro = false; // -playintro
    std::wstring shot;       // -shot <datei.bmp>
    double shot_at = 0;      // -shot-at <s>
    double quit_after = 0;   // -quit <s>
    std::wstring extra;      // weitere Schalter, unverändert angehängt
};

// Argumente für re-silver.exe (ohne den Exe-Namen). Pfade in Anführungszeichen; ein Backslash am Ende wird mit einem
// Punkt gesichert, sonst maskiert er das schließende Anführungszeichen.
std::wstring build_command_line(const Prefs& p);

// Zeile "gebiet/raum" prüfen (nur Buchstaben, Ziffern, Unterstrich, genau ein Schrägstrich): kein Schalter-Einschleusen.
bool valid_room(const std::wstring& room);

}  // namespace silver::launcher
