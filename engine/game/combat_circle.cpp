// Foes without a place in the attack round of their target (docs/module-kampf.md, "Parry roll"): they keep the
// distance of a ring around it and move up when there is room. Rebuilt from the behaviour of 0x45e400 (behaviour
// module 7, levels heroic and grunt), 0x45fbc0, 0x45fd30, 0x45fcf0, 0x45fa50 and 0x4b2730 (GOG 1.23), no code taken
// over.
#include <algorithm>
#include <cmath>

#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {

namespace {

constexpr int kHeroic = 1, kGruntLevel = 2;  // 0x45d5e0: only these two levels lead to 0x45e400
constexpr float kDefaultRadius = 60;         // body radius of a human (character_stats_p + 52)
// The ring in body radii of the target: outer edge and width, wider around a target with a melee weapon (0x50ed80).
constexpr float kRing = 10, kRingWidth = 3, kRingArmed = 16, kRingWidthArmed = 4;
constexpr float kPushRadii = 6;               // own radii: nearer than that it takes the place of a farther one
constexpr float kStepRadii = 3 * 1.7f;        // own radii: up to that it steps forward instead of walking
constexpr int kCheckTicks = 60;               // + 0x524 and + 0x558
constexpr double kPushChance = 11.0 / 101.0;  // randomize_int(0, 0x65) below 11
constexpr float kInView = 0.35202f;           // 0x451190: the target looks towards the figure
constexpr int kTurns = 6;                     // 0x4b2730: up to 180 degrees to both sides, in steps of 30
constexpr float kTurn = 0.5235988f;
constexpr float kDetour = 1.05f;  // own choice: a way that long still counts as a straight line
// Slots of gen_anim.sct (StepK, FastHopB, StepF, FastHopF).
constexpr int kStepBack = 25, kHopBack = 29, kStepForward = 26, kHopForward = 30;
constexpr double kFirstStep = 0.4;  // randomize_int(0, 10) below 4
constexpr bool kOneShot = true;
constexpr uint32_t kRandomLimit = 0x80000000U;

float radius_of(const Fighter* f) {
    return f && f->info && f->info->stats.body_radius > 0 ? float(f->info->stats.body_radius) : kDefaultRadius;
}

float flat_distance(const Vec3& a, const Vec3& b) {
    return std::hypot(b.x - a.x, b.z - a.z);
}

float way_length(const NavPath& way) {
    float length = 0;
    for (size_t i = 1; i < way.points.size(); ++i) length += flat_distance(way.points[i - 1], way.points[i]);
    return length;
}

}  // namespace

// One decision of a foe that may have to wait.
struct CombatSystem::CircleStep {
    CombatSystem& cs;
    Fighter& f;
    Actor& a;
    const Actor& t;
    Circling& c;
    int64_t now;
    float distance, outer, width;

    CircleStep(CombatSystem& system, Fighter& fighter, Actor& figure, const Actor& target)
        : cs(system),
          f(fighter),
          a(figure),
          t(target),
          c(fighter.circling),
          now(system.s_->tick_),
          distance(gap(figure, target)) {
        const ItemInfo* w = cs.weapon_item(t.handle);
        const bool armed = w && (w->type == 1 || w->type == 7);
        const float r = radius_of(cs.fighter(t.handle));
        outer = r * (armed ? kRingArmed : kRing);
        width = r * (armed ? kRingWidthArmed : kRingWidth);
    }

    // Word + 0x540: how many attackers of its target it accepts, itself included.
    int limit() const {
        const EnemyType* e = cs.db_ ? cs.db_->enemy(f.enemy_type) : nullptr;
        const uint32_t word = e ? uint32_t(e->round_limit) : 1U;
        if (!(word & kRandomLimit)) return int(word & 0xffffU);
        if (c.limit <= 0 || now >= c.limit_until) {
            c.limit = 1 + int(cs.roll() * double((word >> 16) & 0x3fffU));
            c.limit_until = now + 300 + int64_t(cs.roll() * 200);
        }
        return c.limit;
    }

    // 0x45fbc0, without itself. Own rule: who cannot act does not count, otherwise he would shut out the others.
    int others() const {
        return int(std::count_if(cs.fighters_.begin(), cs.fighters_.end(), [&](const auto& kv) {
            return kv.first != f.handle && cs.can_strike(kv.second, t.handle);
        }));
    }
    bool room() const { return others() < limit(); }

    void fight() {
        cs.join_round(f);
        stop();
        c.state = Circling::Off;
    }
    void stop() {
        a.path.clear();
        a.path_index = 0;
    }
    void wait() {
        stop();
        c.state = Circling::Wait;
    }

    // 0x45fcf0: the first in line loses his place.
    void push_first() {
        Fighter* first = nullptr;
        for (auto& kv : cs.fighters_)
            if (kv.first != f.handle && cs.can_strike(kv.second, t.handle) && (!first || kv.second.turn < first->turn))
                first = &kv.second;
        if (first) first->turn = 0;
    }

    // 0x45fd30: the first one in line that stands farther from the target.
    bool push_farther() {
        Fighter* out = nullptr;
        for (auto& kv : cs.fighters_) {
            const Actor* o = cs.actor(kv.first);
            if (kv.first == f.handle || !o || !cs.can_strike(kv.second, t.handle) || gap(*o, t) <= distance) continue;
            if (!out || kv.second.turn < out->turn) out = &kv.second;
        }
        if (out) out->turn = 0;
        return out != nullptr;
    }
    bool near_enough_to_push() { return distance < kPushRadii * radius_of(&f) && push_farther(); }

    // 0x451190: in front of the target. Who stands there does not push in.
    bool in_view() const {
        const float yaw = t.yaw / 57.29578f, d = std::max(1.0f, flat_distance(t.position, a.position));
        const Vec3 to = a.position - t.position;
        return (std::sin(yaw) * to.x + std::cos(yaw) * to.z) / d > kInView;
    }

    // 0x4b2730: a point on the ring, first on its own side, then turned to both sides. straight: on its own side.
    bool find_point(Vec3& out, bool& straight) const {
        if (!cs.s_->room_) return false;
        const NavMesh& mesh = cs.s_->room_->mesh;
        const float r = outer - width + float(cs.roll()) * width;
        const float side = std::atan2(a.position.x - t.position.x, a.position.z - t.position.z);
        float turn = 0;
        for (int i = 0; i <= 2 * kTurns; ++i) {
            turn = i % 2 ? kTurn - turn : -turn;  // 0, 30, -30, 60, -60 ...
            const float angle = side + turn;
            const Vec3 p = t.position + Vec3{std::sin(angle) * r, 0, std::cos(angle) * r};
            Vec3 ground;
            if (mesh.floor_at(p.x, p.z, t.position.y) < 0 || !mesh.ground(p, ground)) continue;
            const NavPath way = mesh.find_path(t.position, ground);
            if (!way.found || way_length(way) > r * kDetour) continue;
            out = ground;
            straight = i == 0;
            return true;
        }
        return false;
    }

    bool step(int slot) {
        const AnimEntry* e = cs.move_entry(f, slot);
        const AnimInfo* info = e ? cs.s_->chars_.anim_file(e->file) : nullptr;
        if (!info) return false;
        stop();
        cs.s_->set_anim(a, info->path, info->frames, kOneShot);
        f.step_slot = slot;
        c.state = Circling::Step;
        c.since = now;
        return true;
    }

    // States 0x14, 0x18 and 0x19: small corrections are steps with the eyes on the target, the rest is a walk. Own
    // rule: without a free point on the ring it waits where it is.
    void move_to_ring() {
        wait();
        if (now < c.check_at) return;
        Vec3 p;
        bool straight = false;
        if (!find_point(p, straight)) {
            c.check_at = now + kCheckTicks;
            return;
        }
        const float closer = flat_distance(a.position, t.position) - flat_distance(p, t.position);
        const bool first = cs.roll() < kFirstStep;
        if (straight && closer < 0 && step(first ? kStepBack : kHopBack)) return;
        if (straight && closer >= 0 && closer < kStepRadii * radius_of(&f) && step(first ? kHopForward : kStepForward))
            return;
        a.running = false;
        if (cs.s_->walk_to(a, p)) c.state = Circling::Walk;
        c.check_at = now + kCheckTicks;
    }

    // State 0x16.
    void walk() {
        if (!a.moving()) {
            c.check_at = 0;
            return wait();
        }
        if (near_enough_to_push()) return fight();
        if (now < c.check_at) return;
        c.check_at = now + kCheckTicks;
        if (!a.path.empty() && flat_distance(a.path.back(), t.position) > outer + width) {
            c.check_at = 0;
            move_to_ring();
        }
    }

    // State 0x15.
    void decide() {
        if (room()) return fight();
        wait();
        cs.face(a, t.position);
        c.push_wait -= kThinkTicks;
        if (c.push_wait <= 0) {
            c.push_wait = kCheckTicks;
            if (!in_view() && cs.roll() < kPushChance) {
                push_first();
                return fight();
            }
        }
        if (near_enough_to_push()) return fight();
        if (distance < outer - width || distance > outer + width) move_to_ring();
    }

    // True while the figure circles, false when it goes for its target.
    bool run() {
        if (f.turn) {
            if (others() < limit()) return false;
            f.turn = 0;
        } else if (c.state == Circling::Off && distance > outer) {
            return false;
        }
        if (c.state == Circling::Walk)
            walk();
        else
            decide();
        return c.state != Circling::Off;
    }
};

// Not for figures whose target a script has set, for bosses with an AI of their own and for the levels bezerk, devious
// and cowardly, which have functions of their own in the original. Types without module 7 (bear) have no level.
bool CombatSystem::circles(Fighter& f, Actor& a, const Actor& t) {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    const bool may = e && (e->ai_level == kHeroic || e->ai_level == kGruntLevel);
    if (!may || side(a.handle) != Side::Foe || f.forced || own_ai(f)) {
        f.circling.state = Circling::Off;
        return false;
    }
    if (f.phase != Phase::Idle) return f.circling.state != Circling::Off;
    return CircleStep(*this, f, a, t).run();
}

// The steps carry the figure along, a hit or an order ends them.
void CombatSystem::circle_tick(Fighter& f, Actor& a) {
    if (f.circling.state != Circling::Step) return;
    if (f.phase != Phase::Idle || !a.one_shot) {
        f.circling.state = Circling::Wait;
        return;
    }
    carry_along(f, a, float(s_->tick_ - f.circling.since));
}

// 0x45f310 in states 0x15 and 0x16: a blow that makes it flinch calls it into the round, against whoever struck it.
void CombatSystem::struck_while_circling(Fighter& f, int32_t source) {
    if (f.circling.state == Circling::Off || f.phase != Phase::Hit) return;
    Actor* a = actor(f.handle);
    const Actor* t = actor(source);
    if (!a || !t || t->dead || !hostile(f.handle, source)) return;
    f.target = source;
    CircleStep step(*this, f, *a, *t);
    if (!step.room()) step.push_first();
    step.fight();
}

}  // namespace silver::game
