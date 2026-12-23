// Parry roll of the original (engine/game/combat_parry.cpp, docs/module-kampf.md, "Parry roll"): the chance, who rolls,
// and the three reactions shield, weapon parry and dodge.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "game/char_script.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "gamedata/rules.h"
#include "script/vm.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

constexpr int32_t kGrunt = 156;  // chartemp.sct: "fsgrunt"
constexpr int kWoodShield = 48;
constexpr int kMiss = 100, kHit = 1;  // d100 of the parry roll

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
constexpr bool kRestart = true;  // CharScripts::start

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
        int32_t result = 0;
        const int32_t hold[] = {foe, -1};
        cs->script_call(1, hold, 2, result);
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

// A neutral defends itself as well, but not while it acts a command list: rain/temple waits for the one blow that fells
// nmuscles.
SILVER_TEST_DATA(combat_parry_scene) {
    const GameData data(game_dir);
    for (const bool acting : {false, true}) {
        Duel d(data, kMiss);
        int32_t r = 0;
        const int32_t neutral[] = {d.foe, kTypeNeutral};
        d.cs->script_call(15, neutral, 2, r);
        const Actor& f = *d.s.actor(d.foe);
        const float rad = f.yaw * 3.14159265f / 180.0f;
        const int32_t other =
            d.cs->spawn_enemy(kGrunt, 0, f.position + Vec3{std::sin(rad) * 100, 0, std::cos(rad) * 100}, f.yaw + 180);
        if (acting) d.s.charscripts().start(d.foe, ScriptVm::data_address(0), kRestart);
        d.cs->attack(other, d.foe, 0);
        for (int i = 0; i < 45; ++i) d.s.tick();
        check((d.lost() > 0) == acting, acting ? "acting a scene: it takes the blow" : "a neutral parries");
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
