// dragade nach seinem Auftritt (Karte 3583, docs/module-kampf.md, "dragade im Flug"). KI-Art 16, Exe-Funktion
// 0x4533a0, Zustände 5 bis 15, 23 bis 30. Er schwebt auf einem von vier Sitzplätzen (0x6b7e5c), fliegt im Sturzflug
// zu einem anderen, dreht sich zu David und schießt eine Säurekugel. Jeder sechste Flug endet, ist David näher als
// 500, in einem Schlag auf den Boden; ein Treffer (höchstens alle 500 Takte) löst dasselbe aus.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "gamedata/rules.h"

namespace silver::game {
namespace {

// Zustände der Exe (KI-Block + 0x1ac).
enum : int32_t {
    kPerch = 5,
    kAim = 9,
    kFace = 10,
    kFire = 11,
    kFireEnd = 12,
    kTurn = 13,
    kLaunch = 14,
    kLanding = 15,
    kHitReact = 23,
    kPause = 24,
    kSlamStart = 25,
    kSlam = 26,
    kSlamEnd = 27,
    kRise = 28,
    kSwoop = 29,
    kSwoopLong = 30,
};

// Sitzplätze 0x6b7e5c, 0x6b7e68, 0x6b7e74 und 0x6b7e80 (belegt; der vierte ist nie Ziel, er gilt nur der Wahl).
const Vec3 kPerches[] = {{-10685, 601, 2784}, {-10030, 601, 989}, {-10185, 601, 4470}, {-8913, 601, 2779}};
constexpr int kPauseTicks = 200, kIdleTicks = 60, kHitCooldown = 500;
constexpr float kNearPerch = 300, kSlamReach = 500, kHalfWidth = 150, kSlamLength = 900;
constexpr float kTurnFast = 4, kTurnSlow = 2, kTurnSnap = 2, kTurnAligned = 4;  // Grad je Takt (1/256 Grad in der Exe)
constexpr int kStompEvery = 6;                                                  // Flüge bis zum Schlag
constexpr int kFireFrame = 32, kSlamFrame = 69;
constexpr int kFireballRecord = 52, kFireballSpeed = 35, kSlamRecord = 64;  // Geschossart 45 und misc 29 (damage.sct)
constexpr int kAcidOrb = 5;                                                 // Säure (Element 32 der beiden Sätze)
constexpr int kAnimHit = 21, kAnimTakeOff = 57, kAnimSlam = 64, kAnimSwoop = 88, kAnimAirFire = 131,
              kAnimSwoopLong = 143;

float flat(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

float wrap(float d) {
    while (d > 180) d -= 360;
    while (d < -180) d += 360;
    return d;
}

// Streuung des Schlags aus dem Takt statt aus dem Würfel des Kampfs (eigene Wahl): ein Wurf mehr im Kampf verschiebt
// jeden späteren Kampf des Durchspiel-Laufs (docs/durchspielen.md), und der Schlag fällt selten.
double spread(int64_t tick) {
    return double(((uint32_t(tick) * 2654435761u) >> 8) & 0xffffffu) / double(1u << 24);
}

// 0x453953 bis 0x453a68: der Platz, zu dem er fliegt, nach den Abständen zu den vier Sitzen (ganzzahlig wie in der
// Exe). Sitz 0 am nächsten: der von Sitz 1 und 2, der weiter weg liegt; Sitz 1 oder 2: der andere; sonst Sitz 0.
int pick_perch(const int d[4]) {
    if (d[1] > d[0] && d[0] < d[2] && d[0] < d[3]) return d[1] < d[2] ? 2 : 1;
    if (d[1] < d[0] && d[1] < d[2] && d[1] < d[3]) return 2;
    if (d[2] < d[0] && d[2] < d[1] && d[2] < d[3]) return 1;
    return 0;
}

}  // namespace

void CombatSystem::dragade_start(Fighter& f, Actor& a) {
    dragade_ = {};
    dragade_.handle = a.handle;
    dragade_.state = kPause;
    f.ai = false;
    f.alarmed = true;
    // Stehbild im Flug (Pfad 0x6b7e8c der Exe: dracofly).
    if (const AnimInfo* fly = a.set ? s_->chars_.anim(a.set->folder, "dracofly") : nullptr)
        a.stand_anim = fly->path, a.stand_frames = fly->frames;
}

bool CombatSystem::dragade_steady(int32_t handle) const {
    return dragade_.handle == handle && boss_.handle != handle;
}

// Der Schlag (misc 29, Satz 64 in damage.sct): eine Fläche vor ihm, nur auf die Heldenliste.
void CombatSystem::dragade_slam(const Actor& boss) {
    if (!db_ || size_t(kSlamRecord) >= db_->damage_table.size()) return;
    const std::vector<int32_t>& rec = db_->damage_table[size_t(kSlamRecord)];
    const CharStats own = stats(boss);
    const float yaw = boss.yaw * 3.14159265f / 180.0f;
    const float fx = std::sin(yaw), fz = std::cos(yaw);
    for (const int32_t handle : hero_list()) {
        const Actor* h = actor(handle);
        const float dx = h->position.x - boss.position.x, dz = h->position.z - boss.position.z;
        const float along = dx * fx + dz * fz, across = dx * fz - dz * fx;
        if (along < 0 || along > kSlamLength || std::fabs(across) > kHalfWidth) continue;
        DamageInfo d;
        d.source = boss.handle;
        d.amount = rules::area_damage(rec, own, spread(s_->tick_));
        d.element = uint32_t(rec[10]);
        take_damage(handle, d);
    }
}

void CombatSystem::dragade_tick() {
    if (!dragade_.handle) return;
    Fighter* f = get(dragade_.handle);
    Actor* a = actor(dragade_.handle);
    if (!f || !a || a->dead) {
        dragade_ = {};
        return;
    }
    DragadeRun& r = dragade_;
    const Actor* hero = s_->primary_actor();
    if (boss_.handle == a->handle || f->halted || s_->enemies_paused() || !hero || hero->dead) return;
    if (r.cool > 0) --r.cool;

    auto play = [&](int slot) {
        const AnimEntry* e = move_entry(*f, slot);
        if (const AnimInfo* i = e ? s_->chars_.anim_file(e->file) : nullptr) {
            s_->set_anim(*a, i->path, i->frames, true);
            r.speed = i->root_motion;
            r.last = 0;
        }
    };
    auto stand = [&](const char* name) {
        if (const AnimInfo* i = a->set ? s_->chars_.anim(a->set->folder, name) : nullptr)
            a->stand_anim = i->path, a->stand_frames = i->frames;
    };
    const bool done = !a->one_shot;
    auto reached = [&](int frame) { return done || a->frame >= float(std::min<int>(frame, int(a->anim_frames) - 1)); };
    auto to = [&](int32_t state) { r.state = state; };
    // Drehen auf einen Punkt: bei mehr als limit Grad um step, sonst fertig (snap: dann genau).
    auto turn = [&](const Vec3& at, float step, float limit, bool snap) {
        const float before = a->yaw;
        face(*a, at);
        const float d = wrap(a->yaw - before);
        if (std::fabs(d) > limit) {
            a->yaw = wrap(before + (d > 0 ? step : -step));
            return false;
        }
        if (!snap) a->yaw = before;
        return true;
    };
    // 0x454750: ein Treffer seit der letzten Prüfung, aber höchstens alle 500 Takte; Trefferanimation, dann der Schlag.
    auto flinch = [&] {
        const bool hit = r.hit;
        r.hit = false;
        if (!hit || r.cool > 0) return false;
        r.cool = kHitCooldown;
        play(kAnimHit);
        to(kHitReact);
        return true;
    };

    // Der Sturzflug folgt der Wurzelbewegung der Animation (Knoten 0), am Ziel hält er an (eigene Wahl).
    if (r.state == kSwoop || r.state == kSwoopLong || r.state == kLanding) {
        const float df = std::max(0.0f, a->frame - r.last);
        r.last = a->frame;
        const float yaw = a->yaw * 3.14159265f / 180.0f;
        const float step = std::min(r.speed * df, flat(a->position, r.goal));
        a->position.x += std::sin(yaw) * step;
        a->position.z += std::cos(yaw) * step;
    }

    switch (r.state) {
        case kPause:
            if (r.wait > kPauseTicks)
                to(kPerch);
            else
                ++r.wait;
            break;
        case kPerch: {
            if (r.wait <= kIdleTicks) {
                ++r.wait;
                break;
            }
            int d[4];
            for (int i = 0; i < 4; ++i) d[i] = int(flat(a->position, kPerches[i]));
            const int goal = pick_perch(d);
            r.goal = kPerches[goal];
            r.perch = goal;
            to(flat(a->position, r.goal) > kNearPerch ? kTurn : kAim);
            break;
        }
        case kTurn:
            if (flinch()) break;
            if (turn(r.goal, kTurnFast, kTurnSnap, true)) to(kLaunch);
            break;
        case kLaunch: {
            // Zwischen den Plätzen 1 und 2 der lange Sturzflug, sonst der kurze.
            const bool far = (r.perch == 2 && flat(a->position, kPerches[1]) < kNearPerch) ||
                             (r.perch == 1 && flat(a->position, kPerches[2]) < kNearPerch);
            play(far ? kAnimSwoopLong : kAnimSwoop);
            to(far ? kSwoopLong : kSwoop);
            break;
        }
        case kSwoop:
        case kSwoopLong:
            // Bild 27 bzw. 11 (Flaggen in der Exe), dann wartet er das Ende der Animation ab.
            if (reached(r.state == kSwoop ? 27 : 11)) to(kLanding);
            break;
        case kLanding:
            if (!done) break;
            ++r.count;
            to(kAim);
            break;
        case kAim:
            to(kFace);
            break;
        case kFace:
            if (flinch()) break;
            if (!turn(hero->position, kTurnSlow, kTurnAligned, false)) break;
            if (r.count == kStompEvery && flat(hero->position, a->position) <= kSlamReach) {
                r.count = 0;
                to(kSlamStart);
            } else {
                play(kAnimAirFire);
                to(kFire);
            }
            break;
        case kFire: {
            if (flinch()) break;
            if (!reached(kFireFrame)) break;
            const float height =
                f->info && f->info->stats.body_height > 0 ? float(f->info->stats.body_height) : kDefaultHeight;
            const Vec3 mouth = a->position + Vec3{0, height * 2.0f / 3.0f, 0};
            s_->magic_->enemy_bolt(a->handle, mouth, hero->position + Vec3{0, kChestHeight, 0}, 0, kFireballRecord,
                                   kAcidOrb, kFireballSpeed);
            to(kFireEnd);
            break;
        }
        case kFireEnd:
            if (flinch()) break;
            if (!done) break;
            r.wait = kIdleTicks;
            to(kPerch);
            break;
        case kHitReact:
            if (done) to(kSlamStart);
            break;
        case kSlamStart:
            play(kAnimSlam);
            to(kSlam);
            break;
        case kSlam:
            if (!reached(kSlamFrame)) break;
            dragade_slam(*a);
            stand("dracob");
            to(kSlamEnd);
            break;
        case kSlamEnd:
            if (!done) break;
            stand("dracofly");
            play(kAnimTakeOff);
            to(kRise);
            break;
        case kRise:
            if (!done) break;
            r.wait = 0;
            to(kPerch);
            break;
        default:
            break;
    }
}

}  // namespace silver::game
