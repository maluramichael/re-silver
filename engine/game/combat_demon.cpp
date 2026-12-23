// Feuerdämon in gno/screen6 (Karte 3502, docs/module-kampf.md, "Feuerdämon"). Verhalten 2 der Funktion 83, KI-Funktion
// 0x457970 der Original-Exe. Er schwebt an seinem Platz über dem Becken (0x6b845c, zurück mit 6 je Takt), taucht mit
// 301 (0x458990) auf und wählt dann nach der Folge 0x6b8470: 1 ein Feuerball, der David verfolgt, 2 und 3 ein Imp oder
// Flugimp an einem der 13 Plätze 0x6b84c8 (nur solange weniger als drei Gegner da sind, sonst Feuerball). Auf einen
// Treffer lacht er und schießt zweimal eine Salve aus beiden Händen. Wer ihn beim Lachen oder nach dem Rufen noch
// einmal trifft, macht ihn für 60 Takte wehrlos.
//
// A shot of kind 7 (ice wand, hammer) within 600 makes him raise his guard (dbdefend): from the front nothing hurts him
// then, and he answers with one volley.
//
// Nicht gebaut: das Einblenden (der Rasterer kennt keine Durchsicht) und die Dauertöne.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

// Zustände wie in der Exe (+0x1ac), kStunned ist dort ein eigener Merker.
enum : int32_t {
    kWaiting = 1,
    kAppear = 2,
    kIdle = 3,
    kShot = 4,
    kVolley = 5,
    kSummon = 8,
    kSummoned = 10,
    kLaugh = 11,
    kPhew = 12,
    kGuard = 13,
    kStunned = 14,
};

const Vec3 kHome{545, 640, 7725};
constexpr float kDrift = 6;
const int kPattern[] = {1, 2, 1, 2, 1, 2, 1, 1, 3, 1, 3, 1, 1, 2, 2, 3};
const Vec3 kImpSpots[] = {{1965, 625, 6450},  {765, 625, 6560},  {1865, 625, 6910}, {585, 625, 6880},
                          {1215, 625, 7350},  {1975, 625, 7420}, {-280, 625, 7400}, {1545, 625, 7710},
                          {-1060, 625, 7760}, {290, 625, 8385},  {605, 625, 8425},  {-390, 625, 8375},
                          {-205, 625, 7828}};
constexpr int kAppearTicks = 125;  // Einblenden um 0,008 je Takt
constexpr int kPortalTicks = 80;
constexpr int kStunTicks = 60;
constexpr int kImpType = 100, kWingImpType = 105;        // chartemp.sct
constexpr size_t kHomingDamage = 46, kVolleyDamage = 0;  // damage.sct, Wort 24 der Geschossarten 6 und 10
constexpr int kAnimSummon = 39, kAnimLaugh = 57, kAnimShot = 58, kAnimVolley = 59, kAnimPhew = 74;
constexpr int kAnimGuard = 106;
constexpr int kGuardedKind = 7;     // 0x457b83
constexpr float kGuardRange = 600;  // 0x6aa5e8, measured on the floor plan
constexpr int kSoundShot = 116, kSoundPortal = 241;
// Lage der Hände über und neben dem Dämon (eigene Wahl, die Exe nimmt zwei Knoten des Modells).
constexpr float kHandHeight = 200, kHandSide = 80;

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

}  // namespace

void CombatSystem::demon_bind(Actor& a) {
    demon_ = {};
    demon_.handle = a.handle;
    demon_.state = kWaiting;
    // Bis 301 unsichtbar (die Exe setzt seine Farbe auf 0).
    s_->vars_.set_object_field(
        a.handle, GameVars::kObject, GameVars::kObjectMarks,
        s_->vars_.object_field(a.handle, GameVars::kObject, GameVars::kObjectMarks) | GameVars::kObjectHidden);
}

void CombatSystem::demon_appear(int32_t handle) {
    if (demon_.handle != handle || demon_.state != kWaiting) return;
    demon_.state = kAppear;
    demon_.since = s_->tick_;
    s_->vars_.set_object_field(
        handle, GameVars::kObject, GameVars::kObjectMarks,
        s_->vars_.object_field(handle, GameVars::kObject, GameVars::kObjectMarks) & ~GameVars::kObjectHidden);
}

bool CombatSystem::demon_untouchable(int32_t handle) const {
    return demon_.handle == handle && demon_.state < kIdle;
}

// Exe 0x457b60: not while he laughs or rests after a call, but also out of the stun.
bool CombatSystem::demon_sees_ice(const Actor& a) const {
    const int32_t st = demon_.state;
    if (st < kIdle || st == kGuard || st == kLaugh || st == kSummoned || st == kPhew) return false;
    return std::any_of(shots_.begin(), shots_.end(), [&](const Shot& s) {
        const ItemInfo* w = db_ ? db_->item(s.item) : nullptr;
        const ShotKind* k = w ? shot_kind(w->icon_value) : nullptr;
        return k && k->kind == kGuardedKind && dist_xz(s.pos, a.position) < kGuardRange;
    });
}

// Exe 0x4bb5bf: in the guard (figure state 0x18) blows and shots from the front do no damage.
bool CombatSystem::demon_guards(int32_t handle, float from) const {
    return demon_.handle == handle && demon_.state == kGuard && std::fabs(from) <= kShieldArc;
}

void CombatSystem::demon_tick() {
    if (!demon_.handle) return;
    Fighter* f = get(demon_.handle);
    Actor* a = actor(demon_.handle);
    if (!f || !a || a->dead) {
        demon_ = {};
        return;
    }
    const Vec3 home = kHome - a->position;
    const float away = std::sqrt(home.x * home.x + home.y * home.y + home.z * home.z);
    if (away >= 8) a->position = a->position + home * (kDrift / away);
    if (f->halted || (s_->enemies_paused() && demon_.state != kAppear)) return;

    const int64_t now = s_->tick_;
    const Actor* hero = s_->primary_actor();
    if (!hero || hero->dead) return;

    auto play = [&](int slot) {
        const AnimEntry* e = move_entry(*f, slot);
        if (const AnimInfo* i = e ? s_->chars_.anim_file(e->file) : nullptr)
            play_combat_anim(*f, *a, i->path, i->frames, Phase::Idle, false);
    };
    auto reached = [&](int frame) {
        return !a->one_shot || a->frame >= float(std::min<int>(frame, int(a->anim_frames) - 1));
    };
    auto idle = [&] {
        demon_.state = kIdle;
        demon_.wait = 10 + int(roll() * 42);  // 10 bis 51 (0x4da200)
    };
    // side -1 linke, 1 rechte Hand, 0 dazwischen; homing: das Geschoss verfolgt David.
    auto shoot = [&](int side, bool homing) {
        const float yaw = a->yaw * 3.14159265f / 180.0f;
        const Vec3 from = a->position + Vec3{std::cos(yaw) * kHandSide * float(side), kHandHeight,
                                             -std::sin(yaw) * kHandSide * float(side)};
        s_->magic_->enemy_bolt(a->handle, from, hero->position + Vec3{0, kChestHeight, 0}, homing ? hero->handle : 0,
                               int(homing ? kHomingDamage : kVolleyDamage));
        s_->sinks_.audio->play_sound(0, 0, kSoundShot, false, true, from);
    };
    auto volley = [&](int count) {
        demon_.state = kVolley;
        demon_.volleys = count;
        demon_.shots = 0;
        demon_.tired = false;
        play(kAnimVolley);
    };

    if (demon_.imp_at && now >= demon_.imp_at) {
        demon_.imp_at = 0;
        const int32_t imp =
            spawn_enemy(demon_.winged ? kWingImpType : kImpType, 0, demon_.imp_pos, float(roll() * 360));
        if (Fighter* n = get(imp)) n->ai = true, n->alarmed = true;
    }

    if (f->hits_taken != demon_.hits) {
        demon_.hits = f->hits_taken;
        if (demon_.state >= kIdle && demon_.state != kStunned) {
            if (demon_.tired || demon_.state == kLaugh) {
                demon_.state = kStunned;  // die Trefferanimation läuft schon
                demon_.since = now;
            } else {
                demon_.state = kLaugh;
                play(kAnimLaugh);
            }
            demon_.tired = false;
        }
    }

    if (demon_sees_ice(*a)) {
        demon_.state = kGuard;
        demon_.tired = false;
        play(kAnimGuard);
    }

    if (demon_.state == kIdle || demon_.state == kShot || demon_.state == kVolley || demon_.state == kGuard)
        face(*a, hero->position);
    switch (demon_.state) {
        case kAppear:
            if (now - demon_.since >= kAppearTicks) demon_.state = kIdle, demon_.wait = 10;
            break;
        case kIdle: {
            demon_.tired = false;  // 0x457c32
            if (a->one_shot) break;
            if (demon_.wait > 0) {
                --demon_.wait;
                break;
            }
            const int action = kPattern[size_t(demon_.pattern) % std::size(kPattern)];
            int enemies = 0;
            for (const auto& kv : s_->actors_)
                if (kv.second.prefix('f') && !kv.second.dead && !kv.second.gone) ++enemies;
            if (action != 1 && enemies < 3 && !demon_.imp_at) {
                demon_.state = kSummon;
                demon_.winged = action == 3;
                ++demon_.pattern;
                play(kAnimSummon);
            } else {
                // Zu viele Gegner: Feuerball, die Folge bleibt bei diesem Ruf stehen.
                if (action == 1) ++demon_.pattern;
                demon_.state = kShot;
                play(kAnimShot);
            }
            break;
        }
        case kShot:
            if (reached(40)) shoot(0, true), idle();
            break;
        case kSummon:
            if (reached(29)) {
                // Der Platz am nächsten bei David, aber weiter als 100 (0x4588f0).
                float best = 500000;
                for (const Vec3& p : kImpSpots) {
                    const float d = dist_xz(p, hero->position);
                    if (d > 100 && d < best) best = d, demon_.imp_pos = p;
                }
                demon_.imp_at = now + kPortalTicks;
                s_->magic_->play_3d_fx("SPARK", {demon_.imp_pos}, Vec3(), kPortalTicks);
                s_->sinks_.audio->play_sound(0, 0, kSoundPortal, false, true, demon_.imp_pos);
                demon_.state = kSummoned;
                demon_.tired = true;
            }
            break;
        case kSummoned:
            if (!a->one_shot) demon_.state = kPhew, play(kAnimPhew);
            break;
        case kPhew:
            if (!a->one_shot) idle();
            break;
        case kLaugh:
            if (!a->one_shot) volley(2);
            break;
        case kGuard:
            if (!a->one_shot) volley(1);
            break;
        case kStunned:
            if (a->one_shot)
                demon_.since = now;
            else if (now - demon_.since >= kStunTicks)
                volley(1);
            break;
        case kVolley:
            if (demon_.shots == 0 && reached(18)) shoot(-1, false), demon_.shots = 1;
            if (demon_.shots == 1 && reached(25)) shoot(1, false), demon_.shots = 2;
            if (!a->one_shot) {
                if (--demon_.volleys > 0)
                    demon_.shots = 0, play(kAnimVolley);
                else
                    idle();
            }
            break;
        default:
            break;
    }
}

}  // namespace silver::game
