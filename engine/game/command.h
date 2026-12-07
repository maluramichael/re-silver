#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/vec3.h"

namespace silver::game {

// Eingabe an die Spiellogik als Befehlsobjekt (Koop-Vorarbeit aus docs/xp-build.md, Meilenstein 9): die Logik
// fragt nie Maus oder Tasten ab, sondern bekommt je Takt eine Liste solcher Befehle. Ziele stehen in Raumkoordinaten
// (nicht in Bildschirmpixeln), damit ein Gastgeber Befehle eines Mitspielers mit anderem Bildausschnitt ausführen
// kann. Die Übersetzung von Maus und Tasten macht ein austauschbares Eingabeschema (engine/game/input.h: heute
// "klassisch" wie im Handbuch, später "modern" mit WASD und Aktionstasten, docs/module-spiel.md).
struct Command {
    enum class Kind : uint8_t {
        None,
        MoveTo,        // primären Helden zu `target` schicken (Linksklick gehen, Doppelklick laufen: `run`)
        MoveDir,       // primären Helden in Richtung `direction` (waagrecht, Raumkoordinaten) bewegen, solange der
                       // Befehl je Takt wiederholt wird; Länge 0 = anhalten. Gleitet am Rand des Laufnetzes
                       // (NavMesh::slide), keine Wegsuche. Für das moderne Schema (WASD relativ zur Kamera)
        Stop,          // primären Helden anhalten
        UseExit,       // primären Helden durch Ausgang `exit` schicken (Klick auf das Ausgangssymbol)
        Action,        // Aktion `action` ohne Klickziel (Ziel: `target_actor`, sonst die Logik wählt den nächsten
                       // Gegner im Blickkegel). Kampf ist noch Platzhalter (CombatSink, docs/module-spiel.md)
        SelectHero,    // Held `hero` (0 bis 2) wählen; `add`: zur Auswahl hinzufügen statt allein wählen (Alt)
        SelectAll,     // alle Helden wählen (Handbuch S. 6: Taste ')
        CycleHero,     // nächsten gewählten Helden zum primären machen (Tab, Handbuch S. 6)
        Talk,          // Figur `target_actor` ansprechen (Klick mit Mund-Zeiger, Handbuch S. 15): hingehen, Dialog
        DialogNext,    // Dialog: Zeile weiterschalten (Klick oder Leertaste, Handbuch S. 15)
        DialogAnswer,  // Dialog: Ja/Nein auf eine Frage ('?'), `yes`
        DialogHeroes,  // Dialog: Gefährtenwahl ('+') bestätigen, `heroes` = gewählte Figuren ohne David
        DialogClose,   // Dialog: Händler ('$') verlassen
        SelectOrb,     // Magie (engine/game/magic.h): Kugel `orb` (0 bis 7) für den Helden `hero` (-1 = primär)
                       // ausrüsten, `level` (0 bis 2, -1 = unverändert) wählen (Handbuch S. 13: F1 bis F3)
        CastSpell,     // Magie: Zauber der ausgerüsteten Kugel wirken, `area` Flächenzauber um den Zaubernden,
                       // sonst Fernzauber auf `target_actor` oder, ohne Ziel, auf den Punkt `target`
        SetShots,      // F5 bis F8 (Handbuch S. 7): die gewählten Helden dürfen `shots` Schüsse selbst abgeben
                       // (1, 3, 5, -1 unbegrenzt), solange der Spieler einen anderen Helden führt
    };

    // Aktionen nach Handbuch S. 6 und 7 (klassisch: Strg plus Maus; modern: eigene Tasten). Ranged: Fernwaffe
    // abfeuern (Handbuch S. 7 "Fire ranged weapon"). Shield gilt einen Takt und wird gehalten, solange der Befehl
    // je Takt wiederkommt (docs/module-kampf.md).
    enum class Action : uint8_t {
        None,
        Slash,
        SwipeLeft,
        SwipeRight,
        Lunge,
        Backslash,
        Special,
        Dodge,
        Shield,
        Cast,
        Ranged
    };

    Kind kind = Kind::None;
    int player = 0;    // Spieler, der den Befehl gibt (Koop später; heute immer 0)
    Vec3 target;       // MoveTo: Bodenpunkt in Raumkoordinaten
    Vec3 direction;    // MoveDir: Richtung in der Bodenebene (x, z), Länge 0 bis 1 = Anteil der Geschwindigkeit
    bool run = false;  // MoveTo, MoveDir, UseExit: laufen statt gehen
    int exit = -1;     // UseExit: Ausgangsnummer im Raum (RoomExit::exit)
    int hero = -1;     // SelectHero: Platz in der Gruppe
    bool add = false;  // SelectHero: hinzufügen
    Action action = Action::None;
    int32_t target_actor = 0;     // Action: Kennung einer Figur, 0 = automatisch; Talk: angesprochene Figur
    bool yes = false;             // DialogAnswer
    std::vector<int32_t> heroes;  // DialogHeroes

    static Command talk(int32_t actor) {
        Command c;
        c.kind = Kind::Talk;
        c.target_actor = actor;
        return c;
    }
    static Command dialog_answer(bool yes) {
        Command c;
        c.kind = Kind::DialogAnswer;
        c.yes = yes;
        return c;
    }
    static Command dialog_heroes(std::vector<int32_t> heroes) {
        Command c;
        c.kind = Kind::DialogHeroes;
        c.heroes = std::move(heroes);
        return c;
    }
    int orb = -1;            // SelectOrb: Kugel 0 bis 7 (Reihenfolge der item_table: Feuer ... Licht)
    int level = -1;          // SelectOrb: Stufe 0 bis 2
    int shots = 0;           // SetShots
    bool area = false;       // CastSpell: Flächenzauber
    bool has_point = false;  // Action: `target` ist ein Bodenpunkt, zu dem sich der Held dreht (Klick ins Leere)

    static Command move_to(const Vec3& p, bool run) {
        Command c;
        c.kind = Kind::MoveTo;
        c.target = p;
        c.run = run;
        return c;
    }
    static Command move_dir(const Vec3& d, bool run) {
        Command c;
        c.kind = Kind::MoveDir;
        c.direction = d;
        c.run = run;
        return c;
    }
    static Command use_exit(int exit, bool run) {
        Command c;
        c.kind = Kind::UseExit;
        c.exit = exit;
        c.run = run;
        return c;
    }
    static Command select_hero(int hero, bool add) {
        Command c;
        c.kind = Kind::SelectHero;
        c.hero = hero;
        c.add = add;
        return c;
    }
    static Command act(Action a, int32_t target = 0) {
        Command c;
        c.kind = Kind::Action;
        c.action = a;
        c.target_actor = target;
        return c;
    }
    static Command select_orb(int orb, int level = -1, int hero = -1) {
        Command c;
        c.kind = Kind::SelectOrb;
        c.orb = orb;
        c.level = level;
        c.hero = hero;
        return c;
    }
    static Command set_shots(int shots) {
        Command c;
        c.kind = Kind::SetShots;
        c.shots = shots;
        return c;
    }
    static Command cast(bool area, int32_t target = 0, const Vec3& point = Vec3()) {
        Command c;
        c.kind = Kind::CastSpell;
        c.area = area;
        c.target_actor = target;
        c.target = point;
        return c;
    }
    static Command simple(Kind k) {
        Command c;
        c.kind = k;
        return c;
    }
};

// Lesbare Form für Protokolle.
std::string describe(const Command& c);

}  // namespace silver::game
