#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <initializer_list>

#include "core/vec3.h"

namespace silver::game {

class GameSession;
struct Actor;

// Befehlslisten der Figuren (Karten 3292, 3500): play_char_ai_script (263) und run_char_command_script (277). Eine
// Liste ist ein Feld von int32 im Datenbereich des Raumskripts: je Anweisung [Opcode][Operanden], Länge aus der Tabelle
// der Exe, Ende Opcode 8. Aufbau, Opcodes und Ablauf belegt an der Original-Exe (GOG 1.23, Interpreter 0x467ea0,
// Opcodetabelle 0x6b89f8 mit {Start, Abfrage, Operandenzahl}, 263 = 0x468540, 277 = 0x468580). Der Interpreter ist
// Verhaltensmodul 13 der Figur (Modultabelle 0x6b64b0); 70 bis 72, 79 und 80 schalten Module aus und an.
//   0 x y z       Wegsuche zum Punkt (kommt die Figur nicht an, beginnt die Anweisung neu)
//   1 &Figur      zur Figur drehen        2 x y z   zum Punkt drehen       3 Name slot   Animation einmal
//   4 &Wort       wartet auf ungleich 0   5 n       n Takte warten         6 Nr slot     springt zur Anweisung Nr
//   7             zum Anfang der zuletzt gesetzten Liste                   8             Halt
//   9 &Figur      Gespräch mit Gesten (beide gehen zusammen, drehen sich, je eine Geste)
//   10 x y z      gehen ohne Wegsuche     11 lo hi  zufällig lo bis hi Takte warten
//   12 Code       Hieb in Blickrichtung (226)                              14 / 15       gehen / rennen
//   13/17/31 n Punkte Art   Punkt aus dem Feld (Art 0 zufällig, sonst der Reihe nach):
//                 13 hingehen ohne, 17 mit Wegsuche, 31 mit dem Bogen darauf schießen (29)
//   16 &Wort v    Datenwort setzen        18 &Figur Kugel auf die Figur (30)
//   19 / 20       verschwinden / erscheinen (Flag 0x40: unsichtbar und kein Ziel)
//   21 / 22 &Ding anlegen (229) / ablegen (253)
//   23 / 36       Kugel (30) / Bogen (28) auf das eigene Ziel              24 / 25 Maske Module an (80) / aus (71)
//   26 a b        Modulwert (260)         27        Sprung (41, Animation 34)
//   28 Name n slot  Animation n mal       29 &Figur zur Figur gehen        30 n          Verhaltensvorlage (81)
//   32 a b        Gespräch starten (75)   33 a b c d  Ton (236)            34 a b        Figurenton (149)
//   35            Figur verschwindet aus dem Raum                          37 &Ding      aufheben (202)
//   38 Art        Gegenstand fallen lassen (20)
// Jede Anweisung läuft wie in der Exe: ein Takt Start, dann Abfrage je Takt, bis sie fertig ist.
class CharScripts {
public:
    explicit CharScripts(GameSession& s) : s_(s) {}
    // 277 (restart = true) beginnt von vorn; 263 tauscht nur die Liste, die ab Opcode 7 oder beim ersten Start gilt.
    void start(int32_t actor, int32_t list_address, bool restart);
    void tick();
    void clear() { runs_.clear(); }
    // Zustand einer laufenden Liste, so wie er im Spielstand steht (game/savegame.cpp, ab Version 7).
    struct Entry {
        int32_t actor = 0;
        int32_t head = 0;     // zuletzt gesetzte Liste
        int32_t base = 0;     // laufende Liste
        int32_t pc = 0;       // Wortindex der laufenden Anweisung in base
        int32_t state = 0;    // Zustand wie in der Exe: 0 Anfang, 1 Start, 2 Abfrage, 3 bis 15 Gespräch
        int32_t count = 0;    // Takte oder Durchläufe
        int32_t index = -1;   // Punkt aus dem Feld
        int32_t rounds = 0;   // Gespräch: Runden
        int32_t partner = 0;  // Gespräch: die andere Figur
        Vec3 goal;            // Ziel eines Wegs mit Wegsuche
        bool bad = false;     // unlesbare Liste: nichts tun
    };
    std::vector<Entry> snapshot() const;
    void restore(const std::vector<Entry>& e);
    // Zähler für Protokoll und Tests.
    int active() const { return int(runs_.size()); }
    int32_t pc_of(int32_t actor) const;  // Nummer der laufenden Anweisung (nicht Wortindex), -1 ohne Liste
    bool halted(int32_t actor) const;
    int state_of(int32_t actor) const;   // Zustand wie in der Exe, 17 im Gespräch mit dem Spieler, 0 ohne Liste
    // Zahl der Operanden eines Opcodes (0 bis 38), -1 unbekannt.
    static int argc_of(int op);

private:
    int read(const Entry& r, int idx) const;
    bool start_op(Entry& r, Actor& a);  // false: nächsten Takt erneut starten
    bool poll_op(Entry& r, Actor& a);   // true: nächste (oder dieselbe) Anweisung starten
    void talk(Entry& r, Actor& a);
    void advance(Entry& r) const;
    bool idle(const Actor& a) const;
    bool play(Actor& a, const std::string& name);
    bool walk(Entry& r, Actor& a, const Vec3& p, bool straight);
    int roll(const Entry& r, int lo, int hi) const;  // lo bis hi - 1
    int32_t call(uint32_t function, std::initializer_list<int32_t> args);

    GameSession& s_;
    std::map<int32_t, Entry> runs_;
};

}  // namespace silver::game
