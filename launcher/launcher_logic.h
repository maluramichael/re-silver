#pragma once
// Logik des Launchers ohne Fenster (launcher/launcher.cpp), damit silver_test sie prüft (tests/test_launcher.cpp):
// die Tabelle der Startschalter, aus der die Felder, launcher.ini und die Kommandozeile für re-silver.exe entstehen,
// und der Abgleich dieser Tabelle mit den Parsern der Engine. Die Spieleinstellungen selbst (Anzeige, Ton, Steuerung,
// Intro) liegen in silver.ini (engine/game/settings.h), der Launcher schreibt sie dort hinein.
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace silver::launcher {

// Ein Startschalter mit eigenem Bedienelement. Ein neuer Schalter der Engine bekommt hier seine Zeile.
struct DevSwitch {
    enum Kind { Flag, Value, List };  // List: Werte durch Leerzeichen getrennt, je Wert einmal der Schalter
    enum Tab { Developer, Start };
    const wchar_t* sw;     // "-state"
    const wchar_t* key;    // Schlüssel in launcher.ini
    Kind kind;
    Tab tab;
    const wchar_t* label;  // Beschriftung (ohne den Schalternamen)
    bool wide;             // Textfeld über die ganze Breite
};
extern const DevSwitch kDevSwitches[];
extern const size_t kDevSwitchCount;

struct Prefs {
    std::wstring game_dir;   // -data
    std::wstring room;       // Startraum "gebiet/raum": -game statt des Spielablaufs (-shell)
    bool new_game = false;   // -game ohne Raum: sofort ein neues Spiel
    bool skip_intro = false; // -skipintro
    bool play_intro = false; // -playintro
    std::map<std::wstring, std::wstring> dev;  // Wert je Schalter aus kDevSwitches, Flag: "1"
    std::wstring extra;      // weitere Schalter, unverändert angehängt
};

// Argumente für re-silver.exe (ohne den Exe-Namen). Werte mit Leerzeichen, Backslash oder Anführungszeichen stehen in
// Anführungszeichen; ein Backslash am Ende wird mit einem Punkt gesichert, sonst maskiert er das schließende.
std::wstring build_command_line(const Prefs& p);

// Zeile "gebiet/raum" prüfen (nur Buchstaben, Ziffern, Unterstrich, genau ein Schrägstrich): kein Schalter-Einschleusen.
bool valid_room(const std::wstring& room);

// ---- Abgleich mit der Engine (tests/test_launcher.cpp) ----
// Alle Schalter, die ein C++-Text mit `== "-name"` vergleicht.
std::vector<std::string> parser_switches(const std::string& source);
// Schalter mit Bedienelement (Tabelle oder fester Platz im Fenster) oder begründeter Ausnahme.
bool switch_covered(const std::string& name);
// Alle ini-Schlüssel, die settings.cpp liest (`key == "name"`).
std::vector<std::string> ini_keys(const std::string& settings_source);
// Hat der Schlüssel ein Bedienelement (launcher.cpp schreibt das Feld) oder eine begründete Ausnahme?
bool ini_key_covered(const std::string& key, const std::string& launcher_source);

}  // namespace silver::launcher
