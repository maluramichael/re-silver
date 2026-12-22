#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"

namespace silver::game {

class GameSession;
struct Actor;

// Gegnergeneratoren (Karte 3293): run_enemy_generator (164) und run_wandering_generator (165) mit den Abfragen
// is_generator_finished (9), is_wandering_generator_finished (10), is_generator_active (290) und
// is_wandering_generator_active (291). Aufbau der Skripte und Ablauf an der Original-Exe belegt (GOG 1.23: Einleser
// 0x4c7760 und 0x4c7b70, Zustandsautomaten 0x4c8060 und 0x4c85d0, Abfragen 0x4c67d0 bis 0x4c9440;
// docs/module-kampf.md).
//
// Ein Generator liest sein Datenfeld einmal beim Aufruf (Wörter bis -1) und läuft dann je Takt als Zustandsautomat,
// beginnend nach der Verzögerung. Feindgenerator: Wellen von Gegnern an Türen, Lagen oder im Ring um einen Helden, mit
// Pausen, einer Bedingung für die nächste Welle und Ziel (Held, Lagen). Wanderer: Gruppen, die an Lagen stehen, bis ein
// Held in ihre Nähe kommt, dann angreifen. Beute (Op 10) bekommt der Gegner beim Erzeugen, sie fällt bei seinem Tod.
// Nicht umgesetzt: Unterdrücken der KI (Op 11), Gruppe (Op 6), Befehlslisten der Wanderer (Op 15 und 16), Op 13 und 19
// der Wanderer.
class Generators {
public:
    explicit Generators(GameSession& s) : s_(s) {}

    int32_t run_enemy(int32_t script, int32_t delay);
    int32_t run_wandering(int32_t script, int32_t delay);
    bool finished(int32_t handle) const;  // 9 (Feind) und 10 (Wanderer)
    bool active(int32_t handle) const;    // 290 (Feind) und 291 (Wanderer)
    void tick();
    void clear() { gens_.clear(), next_ = 1; }
    int count() const { return int(gens_.size()); }

    void write_state(std::vector<uint8_t>& out) const;
    // with_loot: the state holds the loot (savegame version 23 and later).
    void read_state(ByteView in, bool apply, bool with_loot = true);

    static constexpr int32_t kBase = 0x00d00000;  // Handles der Generatoren: kBase + 16 * Nummer

private:
    struct Gen {
        bool wandering = false;
        int32_t id = 0;
        int state = 0;
        int64_t start_tick = 0;
        // gelesenes Skript
        int where = -1;  // Op 0: 0 Türen, 1 Lagen, 2 Ring (-1 keine Angabe)
        std::vector<int> doors;
        std::vector<Vec3> points;
        int ring_min = 0, ring_max = 0;
        int order = 0;           // Op 8: 0 fest, 1 der Reihe nach, 2 zufällig
        int waves = 1;           // Op 1
        std::vector<int> types;  // Op 1 (Feind) oder Op 12 (Wanderer)
        int per_wave = 0;        // Op 2, 0 = Länge der Typliste
        int start_mode = 0;      // Op 3
        int target_kind = 0;     // Op 4: 0 Held, 1 Tür, 2 Ziellagen
        std::vector<Vec3> target_points;
        int target_pick = 0;                              // Op 9
        int pause_kind = 0, pause_a = 0, pause_b = 0;     // Op 5
        int trigger = 0, trigger_n = 0, trigger_var = 0;  // Op 7
        int percent = 100;                                // Wanderer Op 18
        int count_kind = -1, count_a = 0, count_b = 0;    // Wanderer Op 14
        std::vector<std::vector<int>> conditions;         // Wanderer Op 17: {Art, Werte...}
        std::vector<int> loot;   // Op 10: item numbers still to be handed out, the last one goes first
        uint32_t loot_mask = 0;  // which enemies carry one, bit = (wave * per_wave + rest - 1) mod 32
        // Ablauf
        int wave = 0, rest = 0, slot = 0, pause = 0, cursor = 0, target_cursor = 0;
        uint32_t rng = 1;
        std::vector<int32_t> members;
    };

    bool parse(Gen& g, int32_t script, bool wandering);
    void tick_enemy(Gen& g);
    void tick_wandering(Gen& g);
    void deal_loot(Gen& g);
    void give_loot(Gen& g, int32_t enemy);
    int rnd(Gen& g, int n);
    int pause_ticks(Gen& g);
    void prune(Gen& g);
    int enemies_in_room() const;
    bool place_free(const Vec3& p) const;
    int32_t spawn(Gen& g, int type, bool use_door, int door, const Vec3& at);
    bool pick_location(Gen& g, int& door, Vec3& at, bool& use_door);
    Vec3 nearest_hero(const Vec3& from) const;
    int32_t hero_target(Gen& g) const;

    GameSession& s_;
    std::vector<Gen> gens_;
    int32_t next_ = 1;
};

}  // namespace silver::game
