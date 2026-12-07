// Rattengott (rain/ratunder) und Tarasque (verdante/swamp3), KI-Art 8, Funktion 0x4697c0, in der Exe "ai_tarra"
// (Karte 3583, docs/module-kampf.md, "Art 8"). Ein Kreislauf aus Nahkampf, geladenem Flächenzauber und schwerem Hieb;
// die Element-Masken wechseln mit der Phase.
#include <algorithm>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

enum : int32_t {
    kInit = 0,
    kDelay = 1,
    kEntry = 2,
    kBegin = 3,
    kFight = 4,
    kQuickCast = 5,
    kCharge = 6,
    kCharging = 7,
    kCasting = 8,
    kRest = 9,
    kWindUp = 10,
    kWinding = 11,
    kStrike = 12,
    kRecover = 13,
};

constexpr int kAiTarra = 8;
constexpr int kAnimEntry = 128, kAnimCharge = 57, kAnimWindUp = 58;
constexpr int32_t kStrikeCode = 16;
// Der Rattengott zaubert sofort, wenn er im Nahkampf mehr als 7 Prozent seines Lebens verliert.
constexpr float kRatShare = 0.07f;
constexpr int32_t kRatgodHandle = 178 << 16;
// Immun gegen alle Zauberelemente, solange er nicht lädt; die oberen Elemente zählen immer 0,22.
constexpr int32_t kAllElements = 0xff, kDamped = 0xff00;

}  // namespace

bool CombatSystem::tarra_kind(const Fighter& f) const {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    return e && e->ai_kind == kAiTarra;
}

bool CombatSystem::tarra_busy(int32_t handle) const {
    return tarra_.handle == handle && tarra_.state != kFight;
}

// Merker 0x8000000: in diesen Zuständen zuckt er nicht.
bool CombatSystem::tarra_steady(int32_t handle) const {
    if (tarra_.handle != handle) return false;
    const int32_t s = tarra_.state;
    return s == kQuickCast || (s >= kCasting && s <= kStrike);
}

void CombatSystem::tarra_tick() {
    if (!tarra_.handle) return;
    Fighter* f = get(tarra_.handle);
    Actor* a = actor(tarra_.handle);
    if (!f || !a || a->dead) {
        tarra_ = {};
        return;
    }
    TarraRun& r = tarra_;
    const Actor* hero = s_->primary_actor();
    if (f->halted || s_->enemies_paused() || !hero || hero->dead) return;

    // Zahlen aus chartemp.sct: Anlauf, Dauer des Nahkampfs, Pause, Schwäche beim Laden.
    const EnemyType* e = db_->enemy(f->enemy_type);
    auto param = [&](int key) {
        for (size_t i = 2; i + 1 < e->ai.size() && e->ai[i] != -1; i += 2)
            if (e->ai[i] == key) return e->ai[i + 1];
        return 0;
    };
    int level = 0;
    for (const EnemyItem& it : e->items)
        if (it.item >= 0 && it.item < 8) level = std::max(0, std::min(2, it.level - 1));
    auto play = [&](int slot) {
        if (!f->info || slot >= int(f->info->anims.move.size())) return;
        const std::string& file = f->info->anims.move[size_t(slot)].file;
        if (const AnimInfo* i = file.empty() ? nullptr : s_->chars_.anim_file(file))
            s_->set_anim(*a, i->path, i->frames, true);
    };
    auto masks = [&](int32_t weak, int32_t immune) {
        set_stat(*a, 116, weak);
        set_stat(*a, 108, immune);
    };
    auto to = [&](int32_t state) {
        r.state = state;
        r.since = s_->tick_;
    };
    auto hold = [&] {
        f->ai = false;
        a->engaged = 0;
        a->path.clear();
        a->path_index = 0;
    };
    auto area = [&] {
        if (s_->magic_) s_->magic_->cast_scripted(a->handle, 0, -1, level, true);
    };
    const bool idle = f->phase == Phase::Idle && !a->one_shot;
    const int64_t passed = s_->tick_ - r.since;

    switch (r.state) {
        case kInit:
            set_stat(*a, 168, stat(*a, 168) | kDamped);
            hold();
            r.next = kCharge;
            r.casts = 0;
            to(kDelay);
            break;
        case kDelay:
            if (passed < param(0)) break;
            play(kAnimEntry);
            to(kEntry);
            break;
        case kEntry:
            if (!a->one_shot) to(kBegin);
            break;
        case kBegin:
            masks(0, kAllElements);
            r.hp_start = a->hp;
            f->ai = true;
            f->alarmed = true;
            to(kFight);
            break;
        case kFight: {
            const bool hurt =
                f->info && f->info->handle == kRatgodHandle && float(r.hp_start - a->hp) > kRatShare * float(a->hp_max);
            if ((passed < param(1) && !hurt) || !idle) break;
            hold();
            to(hurt ? kQuickCast : r.next);
            break;
        }
        case kQuickCast:
            if (!idle) break;
            r.next = kWindUp;
            area();
            to(kCasting);
            break;
        case kCharge: {
            if (!idle) break;
            r.next = kWindUp;
            face(*a, hero->position);
            play(kAnimCharge);
            const int32_t weak = param(3);
            masks(weak, ~weak);
            to(kCharging);
            break;
        }
        case kCharging:
            // Ein Treffer, der ihn zucken lässt, bricht den Zauber ab.
            if (f->phase == Phase::Hit) {
                ++r.casts;
                masks(0, kAllElements);
                to(kRecover);
            } else if (!a->one_shot) {
                masks(0, kAllElements);
                area();
                to(kCasting);
            }
            break;
        case kCasting:
            if (!a->one_shot && passed > 1) to(kRest);
            break;
        case kRest:
            if (passed >= param(2)) to(kBegin);
            break;
        case kWindUp:
            if (!idle) break;
            r.next = kCharge;
            play(kAnimWindUp);
            to(kWinding);
            break;
        case kWinding:
            if (a->one_shot) break;
            // Der Hieb mit doppelter Stärke.
            set_stat(*a, 8, stat(*a, 8) * 2);
            start_attack(*f, *a, kStrikeCode, hero->handle, false, Vec3{});
            to(kStrike);
            break;
        case kStrike:
            if (passed < 5 || f->phase == Phase::Attack) break;
            set_stat(*a, 8, stat(*a, 8) / 2);
            to(kBegin);
            break;
        case kRecover:
            if (idle) to(kBegin);
            break;
        default:
            break;
    }
}

}  // namespace silver::game
