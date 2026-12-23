// Parry roll of the original (docs/module-kampf.md, "Parry roll"): every swing rolls a d100 once per possible victim,
// and a victim the roll favours raises its shield, parries with its weapon or dodges. The controlled hero is left out,
// the player defends by hand. Rebuilt from the behaviour of 0x482f00, 0x4966e0 and 0x4883c0 (GOG 1.23), no code taken
// over.
#include <algorithm>
#include <cmath>
#include <vector>

#include "game/char_script.h"
#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {

namespace {

// Slots of the general movement table (gen_anim.sct), numbers from 0x48ae50, 0x48af40 and 0x47dda0.
constexpr int kDodgeBack = 13, kDodgeRight = 14, kDodgeLeft = 15, kParryRight = 17, kParryLeft = 18;
constexpr bool kHoldLastFrame = false;  // parry and dodge end in the stand
constexpr int kShieldTicks = 60;        // 0x47eb10: how long the shield stays up after the raise
constexpr int kParryLead = 10;          // 0x4883c0: the parry starts this long before frame word 3 of the attack
constexpr float kParryMargin = 10;      // 0x482f00: added to the reach
constexpr float kDefaultRadius = 60;    // body radius of a human (character_stats_p + 52)
constexpr float kSameFacing = 45;       // 0x4883c0: struck from behind there is no reaction
constexpr float kFreeShare = 0.8f;      // own choice: a way counts as free when this much of it is walkable
constexpr float kDegToRad = 0.0174533f;

// Way of the root node up to a frame, turned into the room: x to the figure's right hand, z forward.
Vec3 root_way(const AnimInfo& info, float frame, float yaw) {
    Vec3 v{};
    const std::vector<AnimInfo::RootKey>& keys = info.root;
    for (size_t i = 0; i < keys.size() && float(keys[i].frame) <= frame; ++i) {
        v = {keys[i].x, 0, keys[i].z};
        if (i + 1 == keys.size()) break;
        const AnimInfo::RootKey& n = keys[i + 1];
        const float span = float(n.frame - keys[i].frame);
        const float k = span > 0 ? std::min(1.0f, (frame - float(keys[i].frame)) / span) : 1.0f;
        v.x += (n.x - v.x) * k, v.z += (n.z - v.z) * k;
    }
    const float s = std::sin(yaw * kDegToRad), c = std::cos(yaw * kDegToRad);
    return {v.x * c + v.z * s, 0, v.z * c - v.x * s};
}

float turned(float from, float to) {
    return std::fabs(std::remainder(to - from, 360.0f));
}

float body_radius(const Fighter& f) {
    return f.info && f.info->stats.body_radius > 0 ? float(f.info->stats.body_radius) : kDefaultRadius;
}

bool defending(const Fighter& f) {
    return f.parry_at > 0 || f.phase == Phase::Parry || f.phase == Phase::Dodge || f.phase == Phase::Shield;
}

}  // namespace

// Blows go past a figure that parries, also while its parry is still to come (0x484490).
bool CombatSystem::parrying(const Fighter& f) {
    return f.parry_at > 0 || f.phase == Phase::Parry;
}

// Figures led by an AI of their own keep their states, the roll does not touch them.
bool CombatSystem::own_ai(const Fighter& f) const {
    const int32_t h = f.handle;
    for (const int32_t boss :
         {boss_.handle, demon_.handle, drake_.handle, apoc_.handle, dragade_.handle, impboss_.handle, firel_.handle})
        if (h == boss) return true;
    return rend_busy(h) || plague_busy(h) || shaman_busy(h) || tarra_busy(h);
}

// States that let a figure react (0x482f00, 0x48cd80): not while it strikes, lies, is frozen, jumps or acts a scene.
bool CombatSystem::can_react(const Fighter& f, const Actor& a) const {
    if (a.dead || a.gone || !a.set || a.pending_exit >= 0 || f.halted) return false;
    if (f.phase != Phase::Idle && f.phase != Phase::Hit) return false;
    if (f.phase == Phase::Idle && a.one_shot) return false;
    return !frozen(f) && !lying(a.handle) && f.tele_state < 6 && !own_ai(f);
}

// The d100 of one victim: true when it reacts.
bool CombatSystem::roll_parry(const Actor& a, const Actor& va) {
    const ItemInfo* s = shield_item(va.handle);
    const int chance = rules::hit_chance(stats(a), stats(va), s && s->type == 3 ? s->value_b : 0);
    const int dice = parry_dice_ ? parry_dice_ : 1 + int(roll() * 100);
    return dice >= chance;
}

// Assumption: a neutral with a command list acts a scene and takes the blow. In rain/temple the script waits for the
// one blow that fells nmuscles; what spares the original from a dodge there is not found.
bool CombatSystem::acts_scene(int32_t handle) const {
    return list_of(handle) == 'n' && s_->charscripts_ && s_->charscripts_->has_list(handle);
}

// Once per swing and victim. A victim that is still defending against another blow is asked again in the next tick.
void CombatSystem::parry_round(Fighter& f, Actor& a) {
    const ItemInfo* w = weapon_item(a.handle);
    const float reach = f.reach + kParryMargin + (w ? float(w->reach) * 0.5f : 0.0f);
    for (auto& kv : fighters_) {
        Fighter& v = kv.second;
        Actor* va = actor(kv.first);
        if (!va || va->dead || va->gone || is_primary(kv.first) || defending(v)) continue;
        if (!strikes(a.handle, kv.first) && f.forced != kv.first) continue;
        if (std::find(f.rolled.begin(), f.rolled.end(), kv.first) != f.rolled.end()) continue;
        f.rolled.push_back(kv.first);
        if (!roll_parry(a, *va) || acts_scene(kv.first) || !can_react(v, *va)) continue;
        if (gap(a, *va) - body_radius(v) < reach && turned(a.yaw, va->yaw) > kSameFacing)
            react(v, *va, a, f.contact_frame);
    }
}

// Whether the figure can walk the whole way of a dodge.
bool CombatSystem::way_free(const Fighter& f, const Actor& a, int slot) const {
    const AnimEntry* e = move_entry(f, slot);
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (!info || !s_->room_) return false;
    const Vec3 way = root_way(*info, float(info->frames), a.yaw);
    Vec3 out = a.position;
    s_->room_->mesh.slide(a.position, way, out);
    const Vec3 d = out - a.position;
    return std::hypot(d.x, d.z) >= std::hypot(way.x, way.z) * kFreeShare;
}

void CombatSystem::react(Fighter& f, Actor& a, const Actor& attacker, int contact_frame) {
    face(a, attacker.position);
    const ItemInfo* s = shield_item(a.handle);
    if (s && s->type == 3 && a.shield > 0) {
        f.phase = Phase::Idle;  // out of the flinch
        const AnimEntry* e = move_entry(f, 106);
        const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
        raise_shield(f, a, kShieldTicks + (info ? int(info->frames) : 0));
        return;
    }
    // One side at random, the other one when it is blocked.
    const bool first = roll() < 0.5;
    const int near = first ? kDodgeRight : kDodgeLeft, other = first ? kDodgeLeft : kDodgeRight;
    const int side = way_free(f, a, near) ? near : way_free(f, a, other) ? other : 0;
    const ItemInfo* w = weapon_item(a.handle);
    if (side && w && (w->type == 1 || w->type == 7)) {
        f.step_slot = side == kDodgeLeft ? kParryLeft : kParryRight;
        const int delay = contact_frame - kParryLead;
        if (delay > 0)
            f.parry_at = s_->tick_ + delay;
        else
            start_parry(f, a);
        return;
    }
    start_evade(f, a, side && !way_free(f, a, kDodgeBack) ? side : kDodgeBack);
}

void CombatSystem::start_parry(Fighter& f, Actor& a) {
    f.parry_at = 0;
    const AnimEntry* e = move_entry(f, f.step_slot);
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (info) play_combat_anim(f, a, info->path, info->frames, Phase::Parry, kHoldLastFrame);
}

// A dodge by the roll halves what still hits it (0x4bbf66). The dodge the
// player commands stays the engine's own rule: on the spot, without any damage.
void CombatSystem::start_evade(Fighter& f, Actor& a, int slot) {
    const AnimEntry* e = move_entry(f, slot);
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (!info) return;
    play_combat_anim(f, a, info->path, info->frames, Phase::Dodge, kHoldLastFrame);
    f.evading = true;
    f.step_slot = slot;
    play("whoosh2", a);
}

// Parry and dodge carry the figure along the root node of their animation.
void CombatSystem::parry_tick(Fighter& f, Actor& a) {
    if (f.phase != Phase::Dodge) f.evading = false;
    if (f.evading || f.phase == Phase::Parry) {
        const AnimEntry* e = move_entry(f, f.step_slot);
        const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
        const float frame = float(s_->tick_ - f.phase_start);
        if (info && s_->room_) {
            const Vec3 step = root_way(*info, frame, a.yaw) - root_way(*info, frame - 1, a.yaw);
            Vec3 out = a.position;
            if (s_->room_->mesh.slide(a.position, step, out)) a.position = out;
        }
    }
    if (f.parry_at <= 0 || s_->tick_ < f.parry_at) return;
    f.parry_at = 0;
    if (can_react(f, a)) start_parry(f, a);
}

}  // namespace silver::game
