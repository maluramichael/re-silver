// Charged shots of the magic weapons, the golem of the scroll and the hero nobody sees (docs/module-gegenstaende.md).
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic_items.h"

namespace silver::game {

namespace {

constexpr int kSlotCast = 96;         // "fcast"; the three turning shots 92 to 95 are not built, the hero turns at once
constexpr int kReleaseFrame = 12;     // word 2 of that slot in gen_anim.sct
constexpr bool kOnce = false;         // of play_combat_anim
constexpr int kHomingAfter = 9;       // ticks of straight flight (0x6b8e94, row 1)
constexpr float kHomingTurn = 0.07f;  // share of the way to the target's direction per tick (0x6b8eac, row 1)
constexpr uint32_t kTicksLeft = 0x1020;  // character_stats_p, behind the 0x120 bytes of the original (werewolf.cpp)

float length(const Vec3& v) {
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

}  // namespace

ItemSink::WeaponCharge CombatSystem::weapon_charge(const Actor& a) const {
    return a.hero && s_->sinks_.items ? s_->sinks_.items->weapon_charge(*s_, a) : ItemSink::WeaponCharge::None;
}

bool CombatSystem::can_shoot(int32_t handle) const {
    const Fighter* f = fighter(handle);
    const Actor* a = actor(handle);
    return f && a && (f->ranged >= 0 || weapon_charge(*a) == ItemSink::WeaponCharge::Ready);
}

// Exe 0x484f50: the charge goes as the arm rises, the shot leaves the hand later (release_shot).
bool CombatSystem::start_charged(Fighter& f, Actor& a, int32_t target) {
    if (f.phase != Phase::Idle && f.phase != Phase::Shield) return false;
    const AnimEntry* e = move_entry(f, kSlotCast);
    const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr;
    if (!info) return false;
    if (!target) target = nearest_hostile(a.handle, kRangedReach, kAutoTargetCone);
    if (const Actor* t = target ? actor(target) : nullptr) face(a, t->position);
    f.has_aim = false;
    play_combat_anim(f, a, info->path, info->frames, Phase::Ranged, kOnce);
    f.code = 0;
    f.hit_frame = std::min(kReleaseFrame, std::max(1, int(info->frames) - 1));
    f.hit_done = false;
    f.victim = target;
    f.charged = f.weapon;
    s_->sinks_.items->shot_charge(*s_, a, f.charged, ItemSink::ShotCharge::Take);
    event(CombatEvent::Swing, a.handle, target, 0, 0);
    return true;
}

// Interrupted before the shot has left: the charge comes back (0x47c3d0).
void CombatSystem::charged_tick(Fighter& f, const Actor& a) {
    if (f.charged < 0 || (f.phase == Phase::Ranged && !a.dead)) return;
    if (s_->sinks_.items) s_->sinks_.items->shot_charge(*s_, a, f.charged, ItemSink::ShotCharge::GiveBack);
    f.charged = -1;
}

// Exe 0x475b10. Once the target lies behind the shot or nobody sees it any more, it flies on straight.
void CombatSystem::home_shot(Shot& s, const ShotKind& k) const {
    if (!k.homing || !s.target || s_->tick_ - s.start < kHomingAfter) return;
    const Actor* t = actor(s.target);
    const Vec3 dir = s.vel * (1.0f / std::max(1e-3f, length(s.vel)));
    const Vec3 to = t ? t->position + Vec3{0, body_height_of(s.target) * 0.5f, 0} - s.pos : Vec3{};
    const float way = length(to);
    const bool lost = !t || t->dead || t->gone || way < 1e-3f || magic_items::unseen(*s_, s.target) ||
                      dir.x * to.x + dir.y * to.y + dir.z * to.z <= 0;
    if (lost) {
        s.target = 0;
        return;
    }
    const Vec3 turned = dir + (to * (1.0f / way) - dir) * kHomingTurn;
    s.vel = turned * (k.speed / std::max(1e-3f, length(turned)));
}

// Exe 0x487b50: nobody aims at the figure any more, and it stops its own attack.
void CombatSystem::lose_sight(int32_t handle) {
    for (auto& kv : fighters_) {
        if (kv.second.target == handle) kv.second.target = 0;
        if (kv.second.forced == handle) kv.second.forced = 0;
    }
    if (Fighter* f = get(handle)) f->pending_action = 0;
}

// ---- Golem of the scroll (exe 0x50fca0) ----

bool CombatSystem::is_golem(int32_t handle) const {
    const Fighter* f = fighter(handle);
    return f && (f->type & kTypeGolem) == kTypeGolem;
}

int32_t CombatSystem::spawn_golem(const GolemCall& call) {
    for (auto& kv : fighters_)
        if (Actor* old = is_golem(kv.first) ? actor(kv.first) : nullptr) old->gone = true;
    const int32_t handle = spawn_enemy(call.enemy_type, 0, call.pos, call.yaw);
    Fighter* f = get(handle);
    Actor* a = actor(handle);
    if (!f || !a) return 0;
    f->type |= kTypeNeutral | kTypeGolem;
    a->enemy = false;
    set_level(handle, call.level);
    set_stat(*a, kTicksLeft, call.ticks);
    return handle;
}

// Its time runs on in cutscenes too (0x5133a0). Without a hero on his feet it falls at once.
void CombatSystem::golem_tick(Fighter& f, Actor& a) {
    const int left = stat(a, kTicksLeft) - 1;
    set_stat(a, kTicksLeft, left);
    if (left <= 0 || party_dead_) kill(f, a);
}

}  // namespace silver::game
