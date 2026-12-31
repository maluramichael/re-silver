// Der Feuerboss in verdante/arena (Karte 3583, docs/module-kampf.md, "ffirel"). KI-Art 10, Funktion 0x45a460: er
// steht in einem von fünf Feuerlöchern, schießt, taucht ab, und ruft je verlorenem Viertel Leben Feuergeister, die er
// als Feuerbälle an feste Plätze wirft.
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "script/vm.h"

namespace silver::game {
namespace {

enum : int32_t {
    kWaitParams = 1,
    kUp = 2,
    kDive = 3,
    kRise = 5,
    kRising = 6,
    kSinking = 7,
    kUnder = 8,
    kShoot = 9,
    kShooting = 10,
    kLurk = 12,
    kThrowing = 13,
    kAim = 14,
    kSummon = 15,
    kRetreat = 16,
    kRetreating = 17,
    kHide = 19,
};

constexpr int kAiFirel = 10;
constexpr float kNear = 600, kFreeSpot = 160, kShotSpeed = 25, kShotHeight = 250, kAimHeight = 130;
constexpr int kShotPause = 180, kUnderTicks = 180, kAfterThrow = 60, kFlinchLimit = 120;
constexpr int kAnimRise = 57, kAnimSink = 58, kAnimShoot = 59;
constexpr int kFirstShot = 13, kSecondShot = 20;
constexpr int kMaxPoints = 32;
// Satz 0 aus der Geschosstabelle (Art 10).
constexpr int kShotRecord = 0;

float flat(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

}  // namespace

bool CombatSystem::firel_kind(const Fighter& f) const {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    return e && e->ai_kind == kAiFirel;
}

// 262 an Modul 2: 0 Löcher, 1 ihre Zahl, 2 Startloch, 11 Typ der Geister, 13 Wurfplätze, 14 ihre Zahl.
bool CombatSystem::firel_param(Fighter& f, int32_t key, int32_t value) {
    if (!firel_kind(f) || firel_.handle != f.handle) return false;
    FirelRun& r = firel_;
    auto read = [&](std::vector<Vec3>& out, int count) {
        out.clear();
        for (int i = 0; i < std::min(count, kMaxPoints); ++i) {
            const int32_t at = value + i * 12;
            if (!s_->vm_->is_data_address(at)) break;
            out.push_back(
                {float(s_->vm_->read_word(at, 0)), float(s_->vm_->read_word(at, 1)), float(s_->vm_->read_word(at, 2))});
        }
    };
    // Die Zahlen kommen nach den Listen: erst alle möglichen Plätze lesen, die Zahl kürzt sie.
    if (key == 0) read(r.holes, 5);
    if (key == 1 && value >= 0 && size_t(value) < r.holes.size()) r.holes.resize(size_t(value));
    if (key == 2) r.hole = value;
    if (key == 11) r.sprite = value;
    if (key == 13) read(r.spots, 16);
    if (key == 14 && value >= 0 && size_t(value) < r.spots.size()) r.spots.resize(size_t(value));
    return true;
}

bool CombatSystem::firel_untouchable(int32_t handle) const {
    if (firel_.handle != handle) return false;
    const int32_t s = firel_.state;
    return s == kDive || s == kRise || s == kSinking || s == kUnder || (s >= kRetreat && s <= kHide);
}

bool CombatSystem::firel_steady(int32_t handle) const {
    return firel_.handle == handle && (firel_.state == kShooting || firel_.state == kThrowing);
}

// Das Loch, das einem Helden am nächsten ist (0x45b2b0).
int32_t CombatSystem::firel_nearest_hole() const {
    const FirelRun& r = firel_;
    int32_t pick = r.hole;
    float best = 1e9f;
    for (size_t i = 0; i < r.holes.size(); ++i)
        for (const int32_t handle : hero_list()) {
            const float d = flat(r.holes[i], actor(handle)->position);
            if (d < best) best = d, pick = int32_t(i);
        }
    return pick;
}

// Wurfplatz (0x45b0a0): näher am Boss als der Held, möglichst nah beim Helden, aber nicht auf ihm, und frei.
Vec3 CombatSystem::firel_throw_spot(const Actor& a, const Actor& hero) const {
    const FirelRun& r = firel_;
    Vec3 pick = r.target;
    const float reach = flat(a.position, hero.position);
    float best = 1e9f;
    for (const Vec3& p : r.spots) {
        const float d = flat(hero.position, p);
        if (flat(a.position, p) >= reach || d >= best || d <= 4 * 60) continue;
        bool taken = false;
        for (const auto& kv : s_->actors_)
            if (!kv.second.dead && !kv.second.gone && flat(kv.second.position, p) < kFreeSpot) taken = true;
        if (!taken) best = d, pick = p;
    }
    // Steht der Held direkt davor, findet sich kein Platz: dann der nächste am Boss.
    if (best == 1e9f)
        for (const Vec3& p : r.spots)
            if (flat(a.position, p) < best) best = flat(a.position, p), pick = p;
    return pick;
}

void CombatSystem::firel_tick() {
    if (!firel_.handle) return;
    Fighter* f = get(firel_.handle);
    Actor* a = actor(firel_.handle);
    if (!f || !a || a->dead) {
        firel_ = {};
        return;
    }
    FirelRun& r = firel_;
    const Actor* hero = s_->primary_actor();
    if (f->halted || s_->enemies_paused() || !hero || hero->dead) return;

    auto play = [&](int slot) {
        if (!f->info || slot >= int(f->info->anims.move.size())) return;
        const std::string& file = f->info->anims.move[size_t(slot)].file;
        if (const AnimInfo* i = file.empty() ? nullptr : s_->chars_.anim_file(file))
            s_->set_anim(*a, i->path, i->frames, true);
    };
    auto hide = [&](bool on) {
        const int32_t marks = s_->vars_.object_field(a->handle, GameVars::kObject, GameVars::kObjectMarks);
        s_->vars_.set_object_field(a->handle, GameVars::kObject, GameVars::kObjectMarks,
                                   on ? marks | GameVars::kObjectHidden : marks & ~GameVars::kObjectHidden);
    };
    auto to = [&](int32_t state) {
        r.state = state;
        r.since = s_->tick_;
    };
    auto shoot = [&](const Vec3& at) {
        if (s_->magic_)
            s_->magic_->enemy_bolt(a->handle, a->position + Vec3{0, kShotHeight, 0}, at, 0, kShotRecord, 0,
                                   int(kShotSpeed));
    };
    const int64_t passed = s_->tick_ - r.since;

    // Ein geworfener Feuerball setzt beim Aufschlag einen Geist ab.
    if (r.landing && s_->tick_ >= r.landing) {
        r.landing = 0;
        if (spawn_enemy(r.sprite, r.made++ % 16, r.target, 0) && r.spawns > 0) --r.spawns;
    }
    if (r.state > kWaitParams) {
        if (r.state != kHide && r.state != kSinking && r.state != kUnder && r.state != kRise) face(*a, hero->position);
        // Mehr als 120 Takte im Trefferzustand: er schießt sich frei.
        if (f->phase == Phase::Hit && ++r.flinched > kFlinchLimit) {
            r.flinched = 0;
            to(kShoot);
        }
    }

    switch (r.state) {
        case kWaitParams:
            f->ai = false;
            if (r.holes.empty() || r.spots.empty()) break;
            set_stat(*a, 116, stat(*a, 116) | 2);
            set_stat(*a, 108, stat(*a, 108) | 0x80001);
            set_stat(*a, 168, stat(*a, 168) | 0x330000);
            r.timer = kShotPause;
            r.phase = 1;
            to(kLurk);
            break;
        case kLurk:
            r.hole = firel_nearest_hole();
            to(kDive);
            break;
        case kDive:
            play(kAnimSink);
            to(kSinking);
            break;
        case kSinking:
            if (a->one_shot && passed < 300) break;
            hide(true);
            to(kUnder);
            break;
        case kUnder:
            if (passed >= kUnderTicks) to(kRise);
            break;
        case kRise: {
            if (passed < kUnderTicks || r.holes.empty()) break;
            const Vec3 at = r.holes[size_t(std::max(0, std::min<int32_t>(r.hole, int32_t(r.holes.size()) - 1)))];
            Vec3 ground;
            a->position = s_->room_->mesh.ground(at, ground) && flat(at, ground) < 1 ? ground : at;
            face(*a, hero->position);
            hide(false);
            play(kAnimRise);
            to(kRising);
            break;
        }
        case kRising:
            if (!a->one_shot) to(kUp);
            break;
        case kUp: {
            if (a->one_shot || f->phase != Phase::Idle) break;
            if (gap(*a, *hero) < kNear) {
                to(kDive);
                break;
            }
            // Je verlorenem Viertel ruft er einmal: 1, 2, dann 3 Geister.
            if (r.phase < 4 && a->hp < a->hp_max - a->hp_max / 4 * r.phase) {
                r.spawns = r.phase++;
                to(kSummon);
                break;
            }
            if (--r.timer < 0) to(kShoot);
            break;
        }
        case kShoot:
            play(kAnimShoot);
            r.timer = kShotPause;
            to(kShooting);
            break;
        case kShooting:
            if (passed == kFirstShot || passed == kSecondShot) shoot(hero->position + Vec3{0, kAimHeight, 0});
            if (passed > kSecondShot && !a->one_shot) to(kUp);
            break;
        case kSummon:
            if (r.spawns <= 0) {
                to(kRetreat);
            } else if (--r.timer < 0 && !r.landing) {
                to(kAim);
            }
            break;
        case kAim:
            r.target = firel_throw_spot(*a, *hero);
            face(*a, r.target);
            play(kAnimShoot);
            to(kThrowing);
            break;
        case kThrowing:
            face(*a, r.target);
            if (passed == kFirstShot) shoot(r.target);
            if (passed == kSecondShot) {
                shoot(r.target);
                r.landing = s_->tick_ + std::max(1, int(flat(a->position, r.target) / kShotSpeed));
            }
            if (passed > kSecondShot && !a->one_shot) {
                r.timer = kAfterThrow;
                to(kSummon);
            }
            break;
        case kRetreat:
            play(kAnimSink);
            to(kRetreating);
            break;
        case kRetreating:
            if (a->one_shot && passed < 300) break;
            hide(true);
            to(kHide);
            break;
        case kHide:
            // Unten, bis außer ihm kein Gegner mehr lebt.
            if (!r.landing && enemies_alive() <= 1) to(kUnder);
            break;
        default:
            break;
    }
}

}  // namespace silver::game
