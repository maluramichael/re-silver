#pragma once
// Routenfahrer des Durchspiel-Laufs (docs/durchspielen.md): spielt das Spiel vom neuen Stand an nur mit Handlungen,
// die auch ein Spieler hat (laufen, Ausgang, ansprechen, Klickfläche, Gegenstände, kämpfen, Dialog, Weltkarte). Kein
// debug_goto, keine Skriptvariable. Die Route steht in tests/playthrough/<abschnitt>.route (eine Handlung je Zeile,
// Befehle in command()), die Dialoge blättert der Autopilot. Ohne Fenster und Uhr: der Test
// (tests/test_playthrough.cpp) und das Schaufenster (app/showcase.cpp, silver.exe -showcase) benutzen denselben Fahrer;
// wer zusehen will, hängt sich an on_tick.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/vec3.h"
#include "game/autopilot.h"

namespace silver {
class GameData;
}

namespace silver::game {

class GameSession;
class ItemSystem;
struct Actor;
struct ItemInstance;

// Abschnitte in Spielreihenfolge, je eine Datei <abschnitt>.route.
const std::vector<std::string>& playthrough_sections();
// Zahl der Handlungen in einem Routentext (ohne Leerzeilen und Kommentare).
int route_steps(const std::string& text);

class Playthrough {
public:
    // Session und Rucksack gehören dem Aufrufer; die Session muss `items` als ItemSink haben.
    Playthrough(const GameData& data, GameSession& session, ItemSystem& items);

    std::string save_dir;                           // Spielstände der Abschnitte als Dateien; leer: nur im Speicher
    std::function<void()> on_tick;                  // nach jedem Takt der Session (Zusehen); darf zum Abbrechen werfen
    std::function<void()> before_load;              // vor jedem Laden eines Spielstands
    std::function<void(const std::string&)> print;  // je Zeile; leer: stdout

    // Eine Route ausführen, danach speichern und den Stand gleich wieder laden. false: error() sagt warum, failure()
    // nennt die Zeile (leer, wenn erst das Speichern scheiterte).
    bool run(const std::string& section, const std::string& text);
    // Den Spielstand eines Abschnitts laden (Weitermachen mitten im Lauf).
    bool load(const std::string& section);

    const std::string& error() const { return error_; }
    const std::string& failure() const { return failure_; }
    // Gekennzeichnete Hilfen: Heilen je Raum.
    const std::map<std::string, int>& heals() const { return heals_; }
    int helps() const;
    // Einblendung im Schaufenster: laufender Schritt von `total` und Zahl der Hilfen.
    std::vector<std::string> status(int total) const;
    // Zeile am Ende: "fertig, Hilfen: n".
    std::string finished() const;

private:
    void say(const char* fmt, ...) const;
    bool fail(const std::string& why);
    void tick();
    void survive();
    bool eat(const Actor& a);
    bool eat_up();
    const ItemInstance* best_food(const Actor& a) const;
    bool dead() const;
    bool until(const std::function<bool()>& pred, int max);
    bool free_now() const;
    bool until_free(int max = 20000);
    int32_t state_of(const std::string& room) const;
    const Actor* find_actor(const std::string& id) const;
    const std::vector<std::pair<int, std::string>>& exits_of(const std::string& room);
    int first_step(const std::string& target, const std::set<std::pair<std::string, int>>& closed);
    void attack_blocker();
    bool reachable_foe() const;
    bool leave(int exit, int max = 12000);
    bool go(const std::string& target);
    const ItemInstance* party_item(int type, int32_t* hero) const;
    bool equip(int type);
    int best_weapon() const;
    bool use(int type);
    bool take(int type);
    bool loot();
    bool open_chest(int32_t chest);
    bool talk(const std::string& id);
    bool hostile_left() const;
    int32_t harasser(int32_t target, int max_hp) const;
    bool fight(int max);
    bool ring(int delay);
    bool click_zone(int type);
    bool travel(const std::string& room);
    bool exit_to(const std::string& target);
    bool door(int exit);
    bool walk(const Vec3& to);
    bool buy(int type, const std::string& name);
    bool attack(const std::string& id, int max);
    bool cast(int orb, const std::string& id, int max);
    bool shoot(int orb, const std::string& zone);
    void words(int first, int last);
    void exits(const std::string& room);
    bool command(const std::string& line);
    void look() const;
    bool save(const std::string& section);

    const GameData& data_;
    GameSession& s;
    ItemSystem& items_;
    Autopilot ap_;
    std::string error_, failure_;
    bool help_ = false;  // "heal on": unter einem Drittel heilen, wenn nichts zu essen da ist
    std::map<std::string, int> heals_;
    std::string lesson_;  // Übung aus einer Systemzeile ("lunge")
    std::string last_room_;
    std::string section_, line_;
    int step_ = 0;
    std::map<uint32_t, uint64_t> unhandled_at_entry_;
    std::map<std::pair<std::string, int>, std::vector<std::pair<int, std::string>>> exit_cache_;
    std::map<std::string, std::vector<uint8_t>> memory_;  // Spielstände ohne save_dir
    std::map<std::string, std::string> driver_memory_;    // Zustand des Fahrers dazu (driver_state)
    std::string driver_state() const;
    void restore_driver(const std::string& text);
    mutable std::string pending_;  // angefangene Ausgabezeile
};

}  // namespace silver::game
