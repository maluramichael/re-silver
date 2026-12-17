#pragma once
#include <cstdint>
#include <set>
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

    // Was der Fahrer außerhalb des Spielstands mitführt (Schrittzähler, Dialogzähler, Ausweich- und Abwehrmerker) als
    // eine Zeile Text. Der Durchspiel-Lauf legt sie neben jeden Spielstand, damit ein Lauf ab diesem Stand denselben
    // Verlauf hat wie der volle (Karte 3983). `movies` gehört nicht dazu.
    std::string state() const;
    void restore(const std::string& line);

    // Ausweichen wie ein Spieler, der den Schwung eines Gegners sieht: holt ein Gegner in Reichweite aus und trifft
    // gleich, gibt der Held den Befehl "Ausweichen" (Handbuch S. 7). true: ein Treffer steht bevor, der Held schlägt
    // jetzt nicht zu (ein Hieb legte ihn für sein ganzes Ausholen fest) und weicht aus, sobald es Zeit ist. Nur wenn
    // der Held steht (kein Hieb, kein Treffer); der Kampf-Bot und die Angriffsbefehle des Routenfahrers rufen es vor
    // jedem Schlag.
    // only != 0: nur dessen Schwung zählt (der Held hat ein Ziel und lässt sich von Schwächeren nicht aufhalten).
    bool dodge_swing(GameSession& s, int32_t only = 0);

private:
    uint32_t serial_ = 0;
    bool sidestep(GameSession& s);
    std::set<int32_t> evaded_;                 // Geschosse, denen der Held schon ausgewichen ist
    int64_t defend_since_ = -1;                // seit wann der Held ununterbrochen abwehrt (dodge_swing)
    int64_t grace_until_ = 0;                  // bis dahin schlägt er zu, ohne abzuwehren
    int64_t guard_from_ = 0, guard_last_ = 0;  // Abwehr seit dem letzten eigenen Hieb (dodge_swing)
    int same_ = 0;                             // Schritte, seit sich der Dialog zuletzt geändert hat
};

}  // namespace silver::game
