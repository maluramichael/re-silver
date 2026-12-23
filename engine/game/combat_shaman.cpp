// Der Schamanen-Imp in gno/screen2 (Karte 3583, docs/module-kampf.md, "fsamnimp"). KI-Art 13, Funktion 0x4668d0:
// unsichtbar belebt er gefallene Golems. Solange er lebt, bleibt ein Golem (Merker 0x1000000, chars/golem/golem.sct)
// beim Tod liegen statt zu sterben (0x47e420) und steht auf, wenn der Schamane ihn belebt oder stirbt (0x480450).
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {
namespace {

enum : int32_t {
    kInit = 0,
    kWatch = 1,
    kWalk = 2,
    kArrived = 3,
    kShown = 4,
    kCast = 5,
    kCastEnd = 6,
    kStart = 9,
    kFlee = 10,
    kFight = 12,
};

constexpr float kNear = 500, kFleeDistance = 1200;
constexpr int kPause = 100, kReviveAt = 22;
constexpr int kAnimDie = 38, kAnimRevive = 96, kAnimGetUp = 113;
// gen_anim: unc_fall, unc_pant, unc_up.
constexpr int kAnimFaint = 72, kAnimPant = 73, kAnimWake = 74;
constexpr int kAiShaman = 13;
// object_p + 32: Merker "kann liegen bleiben"; object_p + 24: Merker "liegt" (wie in der Exe).
constexpr uint32_t kClassOffset = 32, kFlagsOffset = 24;
constexpr int32_t kRevivable = 0x1000000, kLying = 0x2000000;
// character_stats_p: Zahl der Tode und ihre Grenze (Golem 4).
constexpr uint32_t kDeathsOffset = 68, kMaxDeathsOffset = 164;

int32_t script_field(const Fighter& f, uint32_t ptr, uint32_t offset) {
    if (f.info)
        for (const ObjectField& field : f.info->fields)
            if (field.ptr == ptr && field.offset == offset) return field.value;
    return 0;
}

}  // namespace

bool CombatSystem::shaman_kind(const Fighter& f) const {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    return e && e->ai_kind == kAiShaman;
}

bool CombatSystem::shaman_busy(int32_t handle) const {
    return shaman_.handle == handle && shaman_.state != kFight;
}

bool CombatSystem::lying(int32_t handle) const {
    return (s_->vars_.object_field(handle, GameVars::kObject, kFlagsOffset) & kLying) != 0;
}

bool CombatSystem::shaman_alive() const {
    for (const auto& kv : fighters_) {
        const Actor* a = actor(kv.first);
        if (a && !a->dead && !a->gone && shaman_kind(kv.second)) return true;
    }
    return false;
}

// Todesroutine einer wiederbelebbaren Figur: liegen bleiben mit halbiertem Leben je Tod (0x47e420).
bool CombatSystem::falls_lying(Fighter& f, Actor& a) {
    if ((script_field(f, GameVars::kObject, kClassOffset) & kRevivable) == 0) return false;
    const int32_t deaths = stat(a, kDeathsOffset) + 1;
    set_stat(a, kDeathsOffset, deaths);
    if (deaths == script_field(f, GameVars::kCharacterStats, kMaxDeathsOffset) || !shaman_alive()) return false;
    set_hp(a, std::max(1, a.hp_max >> std::min(deaths, 30)));
    f.hp_seen = a.hp;
    s_->vars_.set_object_field(a.handle, GameVars::kObject, kFlagsOffset,
                               s_->vars_.object_field(a.handle, GameVars::kObject, kFlagsOffset) | kLying);
    release(f, a);
    play_lying(f, a, kAnimDie);
    log_line("Takt %lld: %s bleibt liegen (Tod %d)", (long long)s_->tick_, a.id.c_str(), int(deaths));
    return true;
}

bool CombatSystem::spared(const Fighter& f, const Actor& a) {
    return a.hero || (f.type & kTypeNeutral) != 0;
}

bool CombatSystem::downed(int32_t handle) const {
    const Actor* a = actor(handle);
    const Fighter* f = fighter(handle);
    return a && f && !a->dead && spared(*f, *a) && lying(handle);
}

// Bewusstlos statt tot, solange Gegner im Raum sind (Exe 0x47f600).
void CombatSystem::knock_out(Fighter& f, Actor& a) {
    if (a.hero && s_->sinks_.items) s_->sinks_.items->hero_falls(*s_, a);
    s_->vars_.set_object_field(a.handle, GameVars::kObject, kFlagsOffset,
                               s_->vars_.object_field(a.handle, GameVars::kObject, kFlagsOffset) | kLying);
    release(f, a);
    play_lying(f, a, kAnimFaint);
    sound_death(f, a);
    log_line("Takt %lld: %s ist bewusstlos", (long long)s_->tick_, a.id.c_str());
    // Für Mods ist ein bewusstloser Held gefallen wie ein toter (docs/modding.md, on_hero_died).
    if (a.hero) {
        event(CombatEvent::HeroDeath, 0, a.handle, 0, 0);
        if (on_hero_died) on_hero_died(a.handle);
    }
    if (a.hero || grandad(a)) hero_fell(a);
}

void CombatSystem::play_lying(Fighter& f, Actor& a, int slot) {
    const AnimEntry* e = move_entry(f, slot);
    if (const AnimInfo* info = e && a.set ? s_->chars_.anim_file(e->file) : nullptr)
        play_combat_anim(f, a, info->path, info->frames, Phase::Dying, true);
    else
        f.phase = Phase::Dying, f.phase_start = s_->tick_, f.phase_frames = 1;
}

// Liegende Helden: aufstehen, sobald kein Gegner mehr da ist oder sie geheilt wurden (0x481ed0), sonst keuchen.
void CombatSystem::downed_tick() {
    const bool fight = !s_->foes().empty();
    for (auto& kv : fighters_) {
        Actor* a = actor(kv.first);
        if (!a || !downed(kv.first)) continue;
        if (!fight || a->hp > 1)
            get_up(kv.second, *a, kAnimWake);
        else if (s_->tick_ - kv.second.phase_start >= kv.second.phase_frames)
            play_lying(kv.second, *a, kAnimPant);
    }
}

void CombatSystem::get_up(Fighter& f, Actor& a, int slot) {
    s_->vars_.set_object_field(a.handle, GameVars::kObject, kFlagsOffset,
                               s_->vars_.object_field(a.handle, GameVars::kObject, kFlagsOffset) & ~kLying);
    a.hold = false;
    f.phase = Phase::Idle;
    const AnimEntry* e = move_entry(f, slot);
    if (const AnimInfo* info = e && a.set ? s_->chars_.anim_file(e->file) : nullptr)
        play_combat_anim(f, a, info->path, info->frames, Phase::Hit, false);
    log_line("Takt %lld: %s steht wieder auf (Leben %d)", (long long)s_->tick_, a.id.c_str(), a.hp);
}

void CombatSystem::shaman_tick() {
    // Ohne Schamanen steht jeder Liegende auf (0x480450).
    const bool alive = shaman_alive();
    for (auto& kv : fighters_)
        if (Actor* g = actor(kv.first))
            if (!alive && !g->dead && lying(kv.first) && !spared(kv.second, *g)) get_up(kv.second, *g, kAnimGetUp);

    if (!shaman_.handle) return;
    Fighter* f = get(shaman_.handle);
    Actor* a = actor(shaman_.handle);
    if (!f || !a || a->dead) {
        shaman_ = {};
        return;
    }
    ShamanRun& r = shaman_;
    const Actor* hero = s_->primary_actor();
    if (f->halted || s_->enemies_paused() || !hero || hero->dead) return;

    // Unsichtbar wie 170: nicht gezeichnet, nicht anwählbar (Exe: Merker 0x40, 0x48fe90 und 0x48ffe0).
    auto hide = [&](bool on) {
        const int32_t marks = s_->vars_.object_field(a->handle, GameVars::kObject, GameVars::kObjectMarks);
        s_->vars_.set_object_field(a->handle, GameVars::kObject, GameVars::kObjectMarks,
                                   on ? marks | GameVars::kObjectHidden : marks & ~GameVars::kObjectHidden);
        if (!on) return;
        for (auto& kv : fighters_) {
            if (kv.second.forced == a->handle) kv.second.forced = 0;
            if (kv.second.target == a->handle) kv.second.target = 0;
            if (Actor* o = actor(kv.first))
                if (o->engaged == a->handle) o->engaged = 0;
        }
    };
    auto to = [&](int32_t state) {
        r.state = state;
        r.since = s_->tick_;
    };
    const bool waited = s_->tick_ - r.since >= kPause;
    const bool walking = a->path_index < a->path.size();
    Actor* corpse = r.corpse ? actor(r.corpse) : nullptr;
    if (corpse && (corpse->dead || !lying(r.corpse))) corpse = nullptr;

    switch (r.state) {
        case kInit:
            hide(true);
            f->ai = false;
            to(kStart);
            break;
        case kStart:
            if (waited) to(kWatch);
            break;
        case kWatch: {
            bool near = false;
            for (const int32_t handle : hero_list()) near = near || gap(*a, *actor(handle)) < kNear;
            if (near) {
                // Auf Abstand gehen (0x452230 mit 1200): von zwölf Richtungen die mit dem größten Abstand zum Helden.
                Vec3 best = a->position;
                float best_d = 0;
                for (int k = 0; k < 12; ++k) {
                    const float ang = float(k) * 3.14159265f / 6;
                    const Vec3 p = a->position + Vec3{std::sin(ang) * kFleeDistance, 0, std::cos(ang) * kFleeDistance};
                    Vec3 g;
                    if (!s_->room_->mesh.ground(p, g) || !s_->room_->mesh.find_path(a->position, g).found) continue;
                    const Vec3 d = g - hero->position;
                    const float far = d.x * d.x + d.z * d.z;
                    if (far > best_d) best_d = far, best = g;
                }
                s_->walk_to(*a, best);
                to(kFlee);
                break;
            }
            if (!waited) break;
            r.since = s_->tick_;
            int32_t revivable = 0, nearest = 0;
            float nearest_d = 1e9f;
            for (const auto& kv : fighters_) {
                const Actor* g = actor(kv.first);
                if (!g || g->dead || g->gone ||
                    (script_field(kv.second, GameVars::kObject, kClassOffset) & kRevivable) == 0)
                    continue;
                ++revivable;
                if (lying(kv.first) && !spared(kv.second, *g) && gap(*a, *g) < nearest_d)
                    nearest = kv.first, nearest_d = gap(*a, *g);
            }
            if (!revivable) {
                // Niemand mehr zu beleben: er zeigt sich und kämpft (die KI der Engine).
                hide(false);
                f->ai = true;
                f->alarmed = true;
                r.state = kFight;
            } else if (nearest) {
                r.corpse = nearest;
                s_->walk_to(*a, actor(nearest)->position);
                r.state = kWalk;
            }
            break;
        }
        case kWalk:
            if (!corpse) {
                to(kWatch);
            } else if (!walking) {
                face(*a, corpse->position);
                to(kArrived);
            } else if (waited) {
                s_->walk_to(*a, corpse->position);
                r.since = s_->tick_;
            }
            break;
        case kArrived:
            if (!corpse) {
                to(kWatch);
                break;
            }
            hide(false);
            to(kShown);
            break;
        case kShown: {
            if (!waited) break;
            const AnimEntry* e = move_entry(*f, kAnimRevive);
            if (const AnimInfo* info = e ? s_->chars_.anim_file(e->file) : nullptr)
                s_->set_anim(*a, info->path, info->frames, true);
            to(kCast);
            break;
        }
        case kCast:
            if (s_->tick_ - r.since < kReviveAt) break;
            if (corpse)
                if (Fighter* g = get(r.corpse)) get_up(*g, *corpse, kAnimGetUp);
            to(kCastEnd);
            break;
        case kCastEnd:
            if (a->one_shot) break;
            hide(true);
            to(kWatch);
            break;
        case kFlee:
            if (!walking) to(kWatch);
            break;
        default:
            break;
    }
}

}  // namespace silver::game
