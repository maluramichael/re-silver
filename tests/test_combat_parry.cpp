// Parry roll of the original (engine/game/combat_parry.cpp, docs/module-kampf.md, "Parry roll"): the chance, who rolls,
// and the three reactions shield, weapon parry and dodge.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "gamedata/rules.h"
#include "script/game_vars.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr int32_t kGrunt = 156;  // chartemp.sct: "fsgrunt"
constexpr int kWoodShield = 48;
constexpr int kMiss = 100, kHit = 1, kBelowEven = 45;  // d100 of the parry roll
constexpr int32_t kBear = 7;                           // "fbear"
constexpr int32_t kNeverReacts = 0x800, kNeverDodges = 0x4000;

std::string num(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f", v);
    return buf;
}

CharStats values(int strength, int dexterity, int armour) {
    CharStats s;
    s.strength = strength, s.dexterity = dexterity, s.armour = armour;
    return s;
}

enum class Facing { David, Away };
constexpr float kDistance = 170;

constexpr bool kFixed = true;  // CombatSystem::set_fixed_rolls

CombatSystem* enter(GameSession& s) {
    s.start_in("gno/boilarea", -1, 2);
    return s.combat();
}

// gno/boilarea without its door scene: David and one grunt that looks at him and stands still.
struct Duel {
    GameSession s;
    CombatSystem* cs;
    int32_t david = 0, foe = 0;
    explicit Duel(const GameData& data, int dice, Facing facing = Facing::David) : s(data), cs(enter(s)) {
        for (int i = 0; i < 5; ++i) s.tick();
        cs->set_fixed_rolls(kFixed, dice);
        const Actor& d = *s.primary_actor();
        david = d.handle;
        const float r = d.yaw * 3.14159265f / 180.0f;
        const Vec3 at = d.position + Vec3{std::sin(r) * kDistance, 0, std::cos(r) * kDistance};
        foe = cs->spawn_enemy(kGrunt, 0, at, facing == Facing::David ? d.yaw + 180 : d.yaw);
        hold();
        s.mutable_actor(foe)->hp_max = 1000;
        cs->set_hp(*s.mutable_actor(foe), 1000);
    }
    int count(CombatEvent::Kind kind, int32_t target) const {
        int n = 0;
        for (const CombatEvent& e : cs->events()) n += e.kind == kind && e.target == target ? 1 : 0;
        return n;
    }
    void begin(Command::Action action = Command::Action::Slash) {
        s.submit(Command::act(action, foe));
        for (int i = 0; i < 200 && cs->fighter(david)->phase != Phase::Attack; ++i) s.tick();
    }
    // One blow of David; true if the foe was in `phase` during it.
    bool strike(Phase phase, Command::Action action = Command::Action::Slash) {
        bool seen = false;
        begin(action);
        for (int i = 0; i < 45; ++i) {
            s.tick();
            const Fighter* f = cs->fighter(foe);
            seen = seen || (f && f->phase == phase);
        }
        return seen;
    }
    void hold() const { hold(foe); }
    void hold(int32_t handle) const {
        int32_t result = 0;
        const int32_t args[] = {handle, -1};
        cs->script_call(1, args, 2, result);
    }
    void mark(uint32_t field, int32_t bits) { s.vars().set_object_field(foe, GameVars::kObject, field, bits); }
    // Strength, dexterity and armour alike.
    void values(int32_t handle, int v) {
        for (const uint32_t offset : {8U, 12U, 44U})
            s.vars().set_object_field(handle, GameVars::kCharacterStats, offset, v);
    }
    int lost() const { return 1000 - s.actor(foe)->hp; }
};

}  // namespace

SILVER_TEST(combat_parry_chance) {
    using rules::hit_chance;
    check(hit_chance(values(30, 20, 0), values(0, 20, 30), 0) == 50, "equal values: 50");
    check(hit_chance(values(10, 15, 0), values(0, 20, 30), 0) == 25, "half as strong: 25");
    check(hit_chance(values(60, 40, 0), values(0, 20, 30), 0) == 75, "twice as strong: 75");
    check(hit_chance(values(60, 40, 0), values(0, 20, 30), 10) == 65, "the shield takes off its word 21");
    check(hit_chance(values(0, 0, 0), values(0, 0, 0), 0) == 100, "without values nobody defends");
}

SILVER_TEST_DATA(combat_parry_data) {
    const GameData data(game_dir);
    const Duel d(data, kHit);
    const CharacterInfo* c = d.cs->database()->character("david");
    for (const int slot : {13, 14, 15, 17, 18, 106, 107, 108}) {
        const AnimEntry& e = c->anims.move[size_t(slot)];
        std::printf("     slot %d: %s (%s)\n", slot, e.name.c_str(), e.file.c_str());
        check(!e.file.empty(), "David has the animation of slot " + num(slot));
    }
    for (const AnimEntry& e : c->anims.attack)
        if (e.group == 2 && !e.file.empty())
            std::printf("     attack %d %s: word 3 %d, hits %d to %d\n", e.slot, e.name.c_str(), e.attack.raw[3],
                        e.attack.hit_from, e.attack.hit_to);
}

// Below the chance the blow lands, at or above it the grunt parries with its sword and loses nothing.
SILVER_TEST_DATA(combat_parry_weapon) {
    const GameData data(game_dir);
    Duel hit(data, kHit);
    check(!hit.strike(Phase::Parry) && hit.lost() > 0, "dice 1: the blow lands, " + num(hit.lost()) + " lost");
    Duel miss(data, kMiss);
    const bool parried = miss.strike(Phase::Parry);
    check(parried && miss.lost() == 0 && miss.count(CombatEvent::Parried, miss.foe) == 1,
          "dice 100: parried, " + num(miss.lost()) + " lost");
    miss.s.tick();
    check(miss.cs->fighter(miss.foe)->phase == Phase::Idle, "afterwards it stands again");
}

SILVER_TEST_DATA(combat_parry_shield) {
    const GameData data(game_dir);
    Duel d(data, kMiss);
    d.cs->equip(d.foe, kWoodShield);
    check(d.strike(Phase::Shield) && d.lost() == 0 && d.count(CombatEvent::Blocked, d.foe) == 1,
          "with a shield it raises the shield");
    check(d.cs->fighter(d.foe)->phase == Phase::Idle, "the shield comes down soon after the blow");
}

// Without a weapon it dodges backwards; what still hits is halved.
SILVER_TEST_DATA(combat_parry_dodge) {
    const GameData data(game_dir);
    Duel plain(data, kHit);
    plain.cs->unequip(plain.foe, plain.cs->fighter(plain.foe)->weapon);
    plain.strike(Phase::Dodge);
    Duel d(data, kMiss);
    d.cs->unequip(d.foe, d.cs->fighter(d.foe)->weapon);
    const Vec3 from = d.s.actor(d.foe)->position;
    const bool dodged = d.strike(Phase::Dodge);
    const Vec3 way = d.s.actor(d.foe)->position - from;
    const float moved = std::sqrt(way.x * way.x + way.z * way.z);
    check(dodged && moved > 20, "without a weapon it dodges, " + num(moved) + " units");
    check(d.lost() == 0 || d.lost() == plain.lost() / 2, "lost " + num(d.lost()) + " instead of " + num(plain.lost()));

    Duel shot(data, kMiss);
    shot.cs->unequip(shot.foe, shot.cs->fighter(shot.foe)->weapon);
    shot.begin();
    shot.s.tick();
    // Held in place, the same blow meets it in the middle of the dodge.
    const Vec3 spot = shot.s.actor(shot.foe)->position;
    for (int i = 0; i < 20; ++i) shot.s.mutable_actor(shot.foe)->position = spot, shot.s.tick();
    check(shot.lost() > 0 && shot.lost() == plain.lost() / 2,
          "hit in the dodge: " + num(shot.lost()) + " of " + num(plain.lost()));
}

// object_p + 24, 0x800: the figure never reacts. object_p + 28, 0x4000: it never dodges.
SILVER_TEST_DATA(combat_parry_marks) {
    const GameData data(game_dir);
    for (const bool marked : {false, true}) {
        Duel d(data, kMiss);
        if (marked) d.mark(GameVars::kObjectFlags, kNeverReacts);
        check(d.strike(Phase::Parry) != marked && (d.lost() > 0) == marked,
              marked ? "with the mark it takes the blow" : "without the mark it parries");
    }
    Duel d(data, kMiss);
    d.cs->unequip(d.foe, d.cs->fighter(d.foe)->weapon);
    d.mark(GameVars::kObjectMarks, kNeverDodges);
    check(!d.strike(Phase::Dodge) && d.lost() > 0, "with the other mark it does not dodge");
    const int32_t bear = d.cs->spawn_enemy(kBear, 0, d.s.actor(d.david)->position, 0);
    check(bear && (d.s.vars().object_field(bear, GameVars::kObject, GameVars::kObjectFlags) & kNeverReacts),
          "the bear brings the mark from its own script");
}

// The room script marks nmuscles with 0x800, so the one scripted blow fells him whatever the dice say.
SILVER_TEST_DATA(combat_parry_temple) {
    const GameData data(game_dir);
    GameSession s(data);
    s.start_in("rain/temple");
    CombatSystem* cs = s.combat();
    cs->set_fixed_rolls(kFixed, kMiss);
    int32_t victim = 0;
    bool reacted = false, fell = false;
    for (int i = 0; i < 1500 && !fell; ++i) {
        s.tick();
        for (const auto& kv : s.actors())
            if (kv.second.id == "nmuscles") victim = kv.first;
        const Fighter* f = cs->fighter(victim);
        reacted = reacted || (f && (f->phase == Phase::Dodge || f->phase == Phase::Parry));
        for (const CombatEvent& e : cs->events()) fell = fell || (e.kind == CombatEvent::Death && e.target == victim);
    }
    check(victim && fell && !reacted, "nmuscles falls to the scripted blow without a dodge");
}

// The shield of a foe never wears. The one of a hero does, takes the whole blow that breaks it and covers 80 degrees.
SILVER_TEST_DATA(combat_shield_rules) {
    const GameData data(game_dir);
    Duel d(data, kMiss);
    d.cs->equip(d.foe, kWoodShield);
    const int whole = d.s.actor(d.foe)->shield;
    d.strike(Phase::Shield);
    d.strike(Phase::Shield);
    check(d.count(CombatEvent::Blocked, d.foe) == 2 && d.s.actor(d.foe)->shield == whole && d.lost() == 0,
          "the shield of the foe keeps its " + num(whole) + " points");

    for (const float side : {-85.0f, -75.0f, 75.0f, 85.0f}) {
        Duel h(data, kHit);
        const int32_t jug = h.s.add_hero("hjug");
        h.s.tick();
        Actor& a = *h.s.mutable_actor(jug);
        const Vec3 foe = h.s.actor(h.foe)->position;
        a.position = foe + Vec3{120, 0, 0};
        h.cs->equip(jug, kWoodShield);
        a.shield = 1;
        const int hp = a.hp;
        h.cs->attack(h.foe, jug, 0);
        for (int i = 0; i < 200 && !h.count(CombatEvent::Blocked, jug) && !h.count(CombatEvent::Hit, jug); ++i) {
            const Vec3 to = h.s.actor(h.foe)->position - a.position;
            a.position = foe + Vec3{120, 0, 0};
            a.yaw = std::atan2(to.x, to.z) * 180.0f / 3.14159265f + side;
            h.cs->attack_at(jug, 0, int(Command::Action::Shield), Vec3());
            h.s.tick();
        }
        const bool covered = std::fabs(side) < 80;
        check((h.count(CombatEvent::Blocked, jug) == 1) == covered && (a.hp == hp) == covered,
              num(side) + " degrees: " + (covered ? "blocked, nothing comes through" : "the blow lands"));
        if (covered) check(a.shield == 0 && h.cs->fighter(jug)->shield < 0, "the blow broke the shield");
    }
}

// Blows go past a figure in its special attack (state 0x22), not past one in a plain swing.
SILVER_TEST_DATA(combat_special_untouched) {
    const GameData data(game_dir);
    for (const bool special : {false, true}) {
        Duel d(data, kHit);
        d.begin();
        for (int i = 0; i < 4; ++i) d.s.tick();  // David's blow comes first
        int32_t r = 0;
        const int32_t swing[] = {d.foe, special ? (3 << 16) | 20 : attack_code::kLunge, 0};
        d.cs->script_call(226, swing, 2, r);
        check(d.cs->fighter(d.foe)->phase == Phase::Attack, "the foe is in its own attack");
        for (int i = 0; i < 20 && !d.cs->fighter(d.david)->hit_done; ++i) d.s.tick();
        check(d.cs->fighter(d.david)->hit_done && (d.lost() == 0) == special,
              special ? "special attack: the blow goes past" : "plain swing: the blow lands");
    }
}

// Attack queue (0x483aa0): a foe does not strike into the swing of its target. While it waits it rolls once for its own
// blow, and if that one would be parried it answers the next blow at it, here from Jug, though the dice are against it.
SILVER_TEST_DATA(combat_parry_guard) {
    const GameData data(game_dir);
    for (const bool weak : {false, true}) {
        // The heroes land at 50 or 83, the foe at 50 or 16: with dice of 45 only the blow of the weak foe is parried.
        Duel d(data, kBelowEven);
        const int32_t jug = d.s.add_hero("hjug");
        d.s.tick();
        d.s.mutable_actor(jug)->position = d.s.actor(d.foe)->position + Vec3{120, 0, 0};
        d.hold(jug);
        d.values(d.david, 60);
        d.values(jug, 60);
        d.values(d.foe, weak ? 20 : 60);
        d.cs->attack(d.foe, d.david, 0);
        const auto swings = [&](int32_t h) { return d.cs->fighter(h)->phase == Phase::Attack; };
        // David swings when the foe is ready to strike.
        for (int i = 0; i < 1500 && !d.cs->fighter(d.foe)->asked; ++i) {
            d.cs->set_hp(*d.s.mutable_actor(d.david), 90);
            if (!swings(d.foe) && d.s.ticks() + 1 >= d.cs->fighter(d.foe)->cooldown_until)
                d.s.submit(Command::act(Command::Action::Slash, d.foe));
            d.s.tick();
        }
        const Fighter* foe = d.cs->fighter(d.foe);
        check(foe->asked && swings(d.david) && !swings(d.foe), "the foe waits for the swing of David");
        check(foe->guard == weak && foe->parry_at == 0, weak ? "it is on its guard" : "it is not on its guard");
        std::vector<uint8_t> state, again;
        d.cs->write_state(state);
        d.cs->read_state({state.data(), state.size()});
        d.cs->write_state(again);
        check(d.cs->fighter(d.foe)->guard == weak && again == state, "the save keeps it");

        int32_t r = 0;
        const int32_t swing[] = {jug, attack_code::kQuick, 0};
        d.cs->script_call(226, swing, 2, r);
        check(swings(jug), "Jug strikes");
        bool parried = false;
        for (int i = 0; i < 6; ++i) {
            d.s.tick();
            foe = d.cs->fighter(d.foe);
            parried = parried || foe->parry_at > 0 || foe->phase == Phase::Parry;
        }
        check(parried == weak && !d.cs->fighter(d.foe)->guard, weak ? "it parries for sure" : "it does not parry");
    }
}

// Struck from behind, in the middle of its own blow or as the controlled hero nobody reacts.
SILVER_TEST_DATA(combat_parry_exceptions) {
    const GameData data(game_dir);
    Duel behind(data, kMiss, Facing::Away);
    check(!behind.strike(Phase::Parry) && behind.lost() > 0, "from behind: no reaction");

    Duel busy(data, kMiss);
    int32_t r = 0;
    const int32_t swing[] = {busy.foe, attack_code::kLunge, 0};
    busy.cs->script_call(226, swing, 2, r);
    check(!busy.strike(Phase::Parry) && busy.lost() > 0, "in its own blow: no reaction");

    Duel hero(data, kMiss);
    hero.cs->attack(hero.foe, hero.david, 0);
    bool reacted = false;
    for (int i = 0; i < 120; ++i) {
        hero.s.tick();
        const Phase p = hero.cs->fighter(hero.david)->phase;
        reacted = reacted || p == Phase::Parry || p == Phase::Dodge || p == Phase::Shield;
    }
    check(!reacted && hero.count(CombatEvent::Hit, hero.david) > 0, "the controlled hero never reacts by himself");
}

// A companion parries the blows of a foe, and a save in the middle of a parry goes on the same way.
SILVER_TEST_DATA(combat_parry_companion) {
    const GameData data(game_dir);
    Duel d(data, kMiss);
    const int32_t jug = d.s.add_hero("hjug");
    d.s.tick();
    d.s.mutable_actor(jug)->position = d.s.actor(d.foe)->position + Vec3{120, 0, 0};
    d.cs->attack(d.foe, jug, 0);
    std::vector<uint8_t> state;
    for (int i = 0; i < 200 && d.count(CombatEvent::Parried, jug) == 0; ++i) {
        d.s.tick();
        if (state.empty() && d.cs->fighter(jug)->parry_at > 0) d.cs->write_state(state);
    }
    check(d.count(CombatEvent::Parried, jug) > 0, "Jug parries the grunt");
    check(!state.empty(), "saved while the parry was still to come");
    if (state.empty()) return;
    d.cs->read_state({state.data(), state.size()});
    std::vector<uint8_t> again;
    d.cs->write_state(again);
    check(d.cs->fighter(jug)->parry_at > 0 && again == state, "the save keeps the pending parry");
}

// Attack round (0x4724f0, 0x483aa0): of three foes around David only the first in line strikes, then the next one, and
// the first again after the third. A save keeps the line, and who dies leaves it.
SILVER_TEST_DATA(combat_attack_round) {
    const GameData data(game_dir);
    Duel d(data, kHit);
    const Actor& david = *d.s.primary_actor();
    std::vector<int32_t> foes{d.foe};
    for (const float side : {70.0f, -70.0f}) {
        const float r = (david.yaw + side) * 3.14159265f / 180.0f;
        const Vec3 at = david.position + Vec3{std::sin(r) * kDistance, 0, std::cos(r) * kDistance};
        foes.push_back(d.cs->spawn_enemy(kGrunt, 0, at, david.yaw + side + 180));
        d.hold(foes.back());
    }
    for (const int32_t foe : foes) d.cs->attack(foe, d.david, 0);

    std::vector<int32_t> order;  // who struck, one entry per swing
    int most = 0;                // swings at the same time
    int64_t last_start = -1;
    const auto fight = [&](size_t swings) {
        order.clear();
        for (int i = 0; i < 1500 && order.size() < swings; ++i) {
            d.cs->set_hp(*d.s.mutable_actor(d.david), 90);
            d.s.tick();
            int now = 0;
            for (const int32_t foe : foes) {
                const Fighter* f = d.cs->fighter(foe);
                if (!f || f->phase != Phase::Attack) continue;
                ++now;
                if (f->phase_start != last_start) order.push_back(foe), last_start = f->phase_start;
            }
            most = std::max(most, now);
        }
    };
    fight(7);
    check(order.size() == 7 && most == 1, "one swing at a time, at most " + num(most));
    if (order.size() < 7) return;
    check(order[0] != order[1] && order[1] != order[2] && order[0] != order[2], "each of the three gets a turn");
    for (size_t i = 3; i < order.size(); ++i) check(order[i] == order[i - 3], "swing " + num(double(i)) + " in line");

    const std::vector<int32_t> before = order;
    std::vector<uint8_t> state, again;
    d.cs->write_state(state);
    d.cs->read_state({state.data(), state.size()});
    d.cs->write_state(again);
    check(again == state, "the save keeps the line");
    fight(3);
    check(order.size() == 3 && order[0] == before[4], "it goes on where it was");

    const int32_t next = order[1];
    d.cs->effect(67, &next, 1);  // kill_char
    fight(5);
    check(order.size() == 5 && std::count(order.begin(), order.end(), next) == 0, "the dead one leaves the line");
    for (size_t i = 3; i < order.size(); ++i) check(order[i] == order[i - 2], "the other two take turns");
}
