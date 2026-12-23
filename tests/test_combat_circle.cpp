// Foes without a place in the attack round circle their target (engine/game/combat_circle.cpp, docs/module-kampf.md,
// "Parry roll"): 0x45e400 and what belongs to it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/combat.h"
#include "game/game_session.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr int32_t kGuard = 34;   // chartemp.sct "sguard": level grunt, accepts one attacker
constexpr int32_t kBear = 7;     // "bear": an AI kind of its own
constexpr int32_t kGrunt = 8;    // "grunt": accepts two
constexpr int32_t kDevious = 9;  // "devious_grunt": another function, no circling
constexpr int32_t kImp = 102;    // "neutral_imp"
constexpr float kClose = 200;    // nearer than 6 radii
constexpr int kSettle = 150, kWatch = 450;
constexpr float kRadius = 60;          // David and the guards (character_stats_p + 52)
constexpr float kNear = 12 * kRadius;  // inner edge of the ring around a target with a sword
constexpr float kFar = 20 * kRadius;   // beyond that a waiting foe comes closer again
constexpr float kPi = 3.14159265f;
constexpr int kLife = 90;

std::string num(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f", v);
    return buf;
}

CombatSystem* enter(GameSession& s) {
    s.start_in("verdante/arena", -1, 2);
    return s.combat();
}

// David in an open room with three foes around him.
struct Crowd {
    GameSession s;
    CombatSystem* cs;
    int32_t david = 0;
    std::vector<int32_t> foes;

    Crowd(const GameData& data, int32_t type) : s(data), cs(enter(s)) {
        for (int i = 0; i < 5; ++i) s.tick();
        cs->set_fixed_rolls(true);
        const Actor& d = *s.primary_actor();
        david = d.handle;
        for (const float side : {0.0f, 40.0f, -40.0f}) {
            const float r = (d.yaw + side) * kPi / 180.0f;
            foes.push_back(cs->spawn_enemy(type, 0, d.position + Vec3{std::sin(r) * 500, 0, std::cos(r) * 500}, 0));
        }
    }
    float distance(int32_t foe) const {
        const Vec3 d = s.actor(foe)->position - s.actor(david)->position;
        return std::hypot(d.x, d.z);
    }
    bool in_reach(int32_t foe) const { return distance(foe) <= cs->melee_reach(foe) + 2 * kRadius; }
    void tick() {
        cs->set_hp(*s.mutable_actor(david), kLife);
        s.tick();
    }
    int fighting() const {
        return int(std::count_if(foes.begin(), foes.end(), [&](int32_t h) { return cs->fighter(h)->turn > 0; }));
    }
    int32_t attacker() const {
        const auto it = std::find_if(foes.begin(), foes.end(), [&](int32_t h) { return cs->fighter(h)->turn > 0; });
        return it == foes.end() ? 0 : *it;
    }
    int32_t waiting() const {
        const auto it = std::find_if(foes.begin(), foes.end(), [&](int32_t h) { return !cs->fighter(h)->turn; });
        return it == foes.end() ? 0 : *it;
    }
    int count(Circling::State state) const {
        return int(std::count_if(foes.begin(), foes.end(),
                                 [&](int32_t h) { return cs->fighter(h)->circling.state == state; }));
    }
    void run(int ticks) {
        for (int i = 0; i < ticks; ++i) tick();
    }
};

}  // namespace

// Of three guards one fights, the other two keep the distance of the ring. When the first one dies, one moves up.
SILVER_TEST_DATA(combat_circle_ring) {
    const GameData data(game_dir);
    Crowd c(data, kGuard);
    c.run(kSettle);
    int most = 0;
    float nearest = 1e9f, farthest = 0;
    for (int i = 0; i < kWatch; ++i) {
        c.tick();
        most = std::max(most, c.fighting());
        for (const int32_t h : c.foes) {
            if (c.cs->fighter(h)->turn) continue;
            nearest = std::min(nearest, c.distance(h));
            farthest = std::max(farthest, c.distance(h));
        }
    }
    check(most == 1 && c.fighting() == 1, "one guard fights at a time, " + num(most));
    check(nearest >= kNear && farthest <= kFar, "the others wait at " + num(nearest) + " to " + num(farthest));
    check(c.in_reach(c.attacker()), "the one with the place stands in reach");

    const int32_t first = c.attacker();
    c.cs->effect(67, &first, 1);  // kill_char
    c.foes.erase(std::find(c.foes.begin(), c.foes.end(), first));
    c.run(kSettle);
    const int32_t next = c.attacker();
    check(next && next != first && c.fighting() == 1, "the next one takes the place");
    check(next && c.in_reach(next), "and has come into reach");
    check(c.count(Circling::Wait) == 1, "the last one still waits");
}

// Word + 0x540: a grunt accepts a second attacker, devious ones have an AI without a limit.
SILVER_TEST_DATA(combat_circle_limits) {
    const GameData data(game_dir);
    Crowd two(data, kGrunt);
    const GameDatabase& db = *two.cs->database();
    check(db.enemy(kGuard)->round_limit == 1 && db.enemy(kGrunt)->round_limit == 2, "limits 1 and 2 in chartemp.sct");
    check(uint32_t(db.enemy(kImp)->round_limit) == 0x80040000U, "imps: a random one from 1 to 4");
    two.run(kSettle);
    check(two.fighting() == 2, "two grunts at David, " + num(two.fighting()));
    Crowd all(data, kDevious);
    all.run(kSettle);
    Crowd bears(data, kBear);
    bears.run(kSettle);
    check(bears.count(Circling::Off) == 3, "bears have no module 7 and do not circle");
    check(all.fighting() == 3, "three devious ones at David, " + num(all.fighting()));
}

// A foe that comes nearer than a farther attacker takes his place (0x45fd30), and so does one that a blow makes flinch
// (0x45fcf0).
SILVER_TEST_DATA(combat_circle_push) {
    const GameData data(game_dir);
    Crowd c(data, kGuard);
    c.run(kSettle);
    const int32_t first = c.attacker();
    const int32_t other = c.waiting();
    const Vec3 middle = c.s.actor(c.david)->position;
    c.s.mutable_actor(first)->position = middle + (c.s.actor(first)->position - middle) * 1.2f;
    c.s.mutable_actor(other)->position = middle + (c.s.actor(other)->position - middle) * (kClose / c.distance(other));
    c.run(CombatSystem::kThinkTicks + 1);
    check(c.cs->fighter(other)->turn > 0 && !c.cs->fighter(first)->turn, "the nearer one takes the place");

    Crowd d(data, kGuard);
    d.run(kSettle);
    const int32_t before = d.attacker(), struck = d.waiting();
    DamageInfo hit;
    hit.source = d.david;
    hit.amount = 1;
    d.cs->take_damage(struck, hit);
    check(d.cs->fighter(struck)->phase == Phase::Hit, "the blow makes it flinch");
    check(d.cs->fighter(struck)->turn > 0 && !d.cs->fighter(before)->turn, "it pushes the first one out");
}

// A save in the middle of a step goes on the same way.
SILVER_TEST_DATA(combat_circle_save) {
    const GameData data(game_dir);
    Crowd c(data, kGuard);
    for (int i = 0; i < kSettle && c.count(Circling::Step) == 0; ++i) c.tick();
    check(c.count(Circling::Step) > 0, "a guard steps back");
    std::vector<uint8_t> state, again;
    c.cs->write_state(state);
    c.cs->read_state({state.data(), state.size()});
    c.cs->write_state(again);
    check(again == state && c.count(Circling::Step) > 0, "the save keeps the ring");
}
