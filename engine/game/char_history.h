#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/vec3.h"

namespace silver::game {

class GameSession;
class SaveAccess;
struct Actor;

// Raumobjekte (Vorsilbe b: Truhen, Mimiks) überdauern den Raumwechsel. Belegt an der Exe (GOG 1.23): sie stehen in
// einer eigenen Liste (0x48a4e0), beim Verlassen schreibt 0x4cc4a0 jedes mit Gebiet und Raum in die Figurengeschichte
// (0x4cbe00: Zustand, Merker, Lage, Inventar), beim Betreten entsteht es wieder; dass vor dem Raumskript, folgt aus
// den Skripten (sie fragen in Skript 0 mit is_char_handle_in_level danach). Hier behält die Figur ihre Kennung, damit
// Objektfelder (Zustand, Schloss, unsichtbar) und Inhalt (game/items_system.h) einfach gelten bleiben.
class CharHistory {
public:
    explicit CharHistory(GameSession& s) : s_(s) {}
    void clear() { rooms_.clear(), heroes_.clear(), staying_.clear(); }
    // 52 char_stay_behind. Belegt (0x4cca00): die Figur kommt mit dem laufenden Gebiet und Raum in die
    // Figurengeschichte. Vermutet (Anlegeseite nicht gelesen): beim nächsten Betreten steht sie wieder da, ein
    // Gefährte wieder in der Gruppe; verdante/monkcave und chains/chain brauchen das nach der Rückblende.
    void stay_behind(const Actor& a);
    // Vor dem Entfernen der Figuren des alten Raums `room`.
    void leave(const std::string& room);
    // Im neuen Raum, vor Skript 0.
    void enter(const std::string& room);
    // create_char hat `created` angelegt: eine gemerkte Figur mit derselben Nummer an derselben Stelle weicht ihr.
    void replaced(const Actor& created);
    // Figur wartet in einem Raum, der gerade nicht geladen ist.
    bool holds(int32_t actor) const;

    // Gefährten, die die Gruppe verlassen (51, Rebellenlager), behalten ihre Werte. Belegt: die Exe schreibt sie in
    // dieselbe Geschichte (0x4cc9e0, 0x4cbc90: Stufe, Lebens- und Magiepunkte, ausgerüstete Plätze) und liest sie
    // beim Wiederanlegen (0x4cd4f0, 0x4cd090). Der Rucksack hängt hier am Heldennamen und bleibt von selbst.
    void keep_hero(const Actor& a);
    // `a` ist eine neu angelegte Figur dieser Nummer: Werte und Kugel zurückgeben (ohne Eintrag: nichts).
    void restore_hero(Actor& a);

private:
    friend class SaveAccess;
    struct Entry {
        int32_t handle = 0, handle_id = 0;
        std::string id;
        Vec3 position;
        float yaw = 0;
        bool hero = false;
    };
    struct Hero {
        int32_t handle = 0;  // letzte Figur: ihre Objektfelder tragen die Werte
        int32_t hp_max = 0, mp = 0, mp_max = 0, orb = -1;
    };
    GameSession& s_;
    std::map<std::string, std::vector<Entry>> rooms_;
    std::map<int32_t, Hero> heroes_;  // Figurnummer
    std::vector<Entry> staying_;      // seit dem Betreten mit 52 gemerkt, noch im laufenden Raum
};

}  // namespace silver::game
