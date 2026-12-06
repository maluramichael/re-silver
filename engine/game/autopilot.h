#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace silver::game {

class GameSession;

// Klickt wie ein geduldiger Spieler durch (-autopilot und die Handlungstests): Filme aus Skripten beenden, Zeilen
// ohne Eingabe nach 40 Takten weiterklicken, Fragen mit Ja beantworten, die Gefährtenwahl mit allen Angebotenen
// bestätigen, Händler schließen. Er löst keine Rätsel und läuft nirgends hin. Die weiteren Haken sind Werkzeuge für
// Tests, die Raumwechsel prüfen und nicht den Kampf. Grundlage für den Lauf durch die ganze Handlung (Karte 3297).
class Autopilot {
public:
    bool auto_movies = true;  // Filme sofort beenden (aus: die Ansicht überspringt sie selbst)
    bool yes = true;          // Antwort auf Fragen
    bool zones = false;       // alle 100 Takte die Klickflächen des Raums anklicken
    bool kill = false;        // ab Takt 100 Gegner entfernen (Kampf gewonnen)
    bool heal = false;        // Helden heilen
    bool fight = false;       // wie ein Spieler zuschlagen: nächster Gegner, solange der Spieler führt (273 = 1)

    std::vector<std::string> movies;  // beendete Filme in Reihenfolge
    int n = 0;                        // Zahl der Schritte

    // Einmal vor jedem Takt der Session.
    void step(GameSession& s);

private:
    uint32_t serial_ = 0;
    int same_ = 0;  // Schritte, seit sich der Dialog zuletzt geändert hat
};

}  // namespace silver::game
