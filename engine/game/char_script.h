#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace silver::game {

class GameSession;

// Befehlslisten der Figuren (Karte 3292): play_char_ai_script (263) und run_char_command_script (277). Eine Liste ist
// ein Feld von int32 im Datenbereich des Raumskripts: je Anweisung [Opcode][Operanden], Länge aus der Tabelle der Exe,
// Ende Opcode 8 (die Figur bleibt dort stehen). Aufbau, Opcodes und Ablauf belegt an der Original-Exe (GOG 1.23,
// Interpreter 0x467ea0, Opcodetabelle 0x6b89f8, Funktionen 263 = 0x468540 und 277 = 0x468580, docs/module-handlung.md):
//   0 x y z       Wegsuche zum Punkt, blockiert bis angekommen      1 &Figur   zur Figur drehen
//   2 x y z       zum Punkt drehen                                  3 Name slot  Animation einmal
//   4 &Wort       wartet bis das Datenwort ungleich 0 ist           5 n        n Takte warten
//   6 Nr slot     springt zur Anweisung Nr                          7          zurück an den Anfang
//   8             Halt                                              9 &Figur   Gespräch (hier ohne Wirkung)
//   10 x y z      Gehen ohne Wegsuche                               11 lo hi   zufällig lo bis hi Takte warten
//   13/17 n pts m Punkt aus Feld (zufällig oder der Reihe nach), 13 ohne, 17 mit Wegsuche
//   16 &Wort v    Datenwort setzen                                  28 Name n slot  Animation n mal
//   29 &Figur     zur Figur gehen
// Ohne Wirkung (vermutet, nur weitergeschaltet): 12, 14, 15, 18 bis 27, 30 bis 38.
// Die Anweisung läuft wie in der Exe: ein Takt Start, dann Abfrage je Takt bis sie fertig ist.
class CharScripts {
public:
    explicit CharScripts(GameSession& s) : s_(s) {}
    // 277 (restart = true) beginnt von vorn; 263 setzt die Liste nur, wenn die Figur noch keine hat (die Exe tauscht
    // den Kopf, er wirkt erst am Anfang oder nach Opcode 7).
    void start(int32_t actor, int32_t list_address, bool restart);
    void tick();
    void clear() { runs_.clear(); }
    // Spielstand (game/savegame.cpp, Version 7): Zustand jeder laufenden Liste.
    struct Entry {
        int32_t actor = 0, head = 0, pc = 0, count = 0;
        bool polling = false, halted = false, bad = false;
    };
    std::vector<Entry> snapshot() const;
    void restore(const std::vector<Entry>& e);
    // Zähler für Protokoll und Tests.
    int active() const { return int(runs_.size()); }
    int32_t pc_of(int32_t actor) const;  // Nummer der laufenden Anweisung (nicht Wortindex), -1 ohne Liste
    bool halted(int32_t actor) const;
    // Zahl der Operanden eines Opcodes (0 bis 38), -1 unbekannt.
    static int argc_of(int op);

private:
    struct Run {
        int32_t head = 0;       // Datenadresse der Liste
        int pc = 0;             // Wortindex der laufenden Anweisung
        bool polling = false;   // Start gelaufen, wartet auf die Abfrage
        int count = 0;          // Zähler der Anweisung (Takte, Durchläufe)
        bool halted = false;
        bool bad = false;       // unlesbare Liste: nichts tun
    };
    bool step(Run& r, int32_t handle);
    int read(const Run& r, int idx) const;

    GameSession& s_;
    std::map<int32_t, Run> runs_;
};

}  // namespace silver::game
