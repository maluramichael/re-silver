// Eisdrache fbludraco in winter/palace33 nach seinem Auftritt (Karte 3583, docs/module-kampf.md, "Eisdrache").
// KI-Funktion 0x4589c0 der Original-Exe, Zustände 4 bis 20 in einer Schleife: drei verfolgende Eisgeschosse, ein
// Sprühatem, 600 Takte offen für Klingen, ein Flug mit drei Geschossen, offen für Feuer, ein großes Geschoss, ein
// zweiter Flug. Kommt David näher als 1200, hebt er ab und lässt alle 200 Takte Eis zwischen beiden niedergehen.
// Sonst ist er gegen alles außer Feuer immun (Feuer 0,22), Eis heilt ihn. Ein Treffer schließt das offene Fenster.
#include <algorithm>
#include <cmath>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

constexpr int32_t kImmune = int32_t(0xfffbfffeu), kBlades = 0x200000, kIce = 2;
constexpr float kClose = 1200, kFacing = 0.707f;
constexpr int kFrozenTicks = 150;
constexpr int kWindowTicks = 600, kAfterHit = 511, kRestTicks = 150, kHoverFirst = 50, kHoverEvery = 200;
// Geschossarten 19 (verfolgt), 20 (Sprühatem, doppeltes Tempo) und 21: Satz in damage.sct und Weg je Takt.
constexpr int kHomingRecord = 3, kHomingSpeed = 35, kSprayRecord = 4, kSpraySpeed = 70, kBigRecord = 5, kBigSpeed = 25,
              kIceOrb = 1;
constexpr int kHoverRecord = 20;  // area_ice_fx_scripts 7
constexpr int kSprayAt[] = {40, 45, 48,  54,  58,  61,  64,  69,  72,  78,  80,  85, 88,
                            93, 98, 101, 105, 108, 113, 116, 122, 126, 128, 134, 136};
constexpr int kAnimLand = 2, kAnimTakeOff = 4, kAnimAfterWindow = 5, kAnimSpray = 14, kAnimOpenAir = 15, kAnimRest = 33,
              kAnimRoar = 34, kAnimHead = 58, kAnimAirShot = 59, kAnimShoot = 82, kAnimWindowEnd = 101,
              kAnimWindow = 103;

}  // namespace

void CombatSystem::drake_bind(Actor& a) {
    drake_ = {};
    drake_.handle = a.handle;
    set_stat(a, 108, kImmune);
    set_stat(a, 112, kIce);
    set_stat(a, 116, 0);
    set_stat(a, 168, ~kImmune);
}

// 0x48cf20: die Figur steht vereist, handelt nicht und nimmt keinen Schaden. until < 0: bis der Drache tot ist.
void CombatSystem::freeze(Fighter& f, Actor& a, int64_t until) {
    f.frozen_until = until;
    f.phase = Phase::Idle;
    f.target = f.forced = f.pending_action = 0;
    a.path.clear();
    a.path_index = 0;
}

// Der nächste noch nicht vereiste Gefährte (Auftritt: Takt 70 und 90).
void CombatSystem::freeze_companion() {
    for (const int32_t handle : hero_list()) {
        Fighter* f = get(handle);
        Actor* a = actor(handle);
        if (!f || !a || is_primary(handle) || frozen(*f)) continue;
        freeze(*f, *a, -1);
        return;
    }
}

bool CombatSystem::frozen(const Fighter& f) const {
    return f.frozen_until < 0 || (f.frozen_until > 0 && f.frozen_until > s_->tick_);
}

void CombatSystem::thaw() {
    for (auto& kv : fighters_) kv.second.frozen_until = 0;
}

void CombatSystem::drake_tick() {
    if (!drake_.handle) return;
    Fighter* f = get(drake_.handle);
    Actor* a = actor(drake_.handle);
    if (!f || !a || a->dead) {
        thaw();
        drake_ = {};
        return;
    }
    DrakeRun& r = drake_;
    const bool hit = r.hit;
    r.hit = false;
    const Actor* hero = s_->primary_actor();
    if (r.state < 4 || f->halted || s_->enemies_paused() || !hero || hero->dead) return;

    auto play = [&](int slot) {
        if (!f->info || slot >= int(f->info->anims.move.size())) return;
        const std::string& file = f->info->anims.move[size_t(slot)].file;
        if (const AnimInfo* i = file.empty() ? nullptr : s_->chars_.anim_file(file))
            s_->set_anim(*a, i->path, i->frames, true);
    };
    // Stehbild am Boden (dracob) oder in der Luft (dracofly), 0x48e560.
    auto stand = [&](const char* name) {
        if (const AnimInfo* i = a->set ? s_->chars_.anim(a->set->folder, name) : nullptr)
            a->stand_anim = i->path, a->stand_frames = i->frames;
    };
    const bool done = !a->one_shot;
    auto reached = [&](int frame) { return done || a->frame >= float(std::min<int>(frame, int(a->anim_frames) - 1)); };
    auto to = [&](int32_t state) {
        r.state = state;
        r.count = 0;
    };
    auto close_window = [&] {
        r.window = false;
        set_stat(*a, 108, kImmune);
        set_stat(*a, 168, ~kImmune);
        set_stat(*a, 116, 0);
    };
    const float height = f->info && f->info->stats.body_height > 0 ? float(f->info->stats.body_height) : kDefaultHeight;
    const Vec3 mouth = a->position + Vec3{0, height * 2.0f / 3.0f, 0};
    auto shoot = [&](int record, int speed, bool homing) {
        const Vec3 chest = hero->position + Vec3{0, kChestHeight, 0};
        s_->magic_->enemy_bolt(a->handle, mouth, chest, homing ? hero->handle : 0, record, kIceOrb, speed);
    };
    const float away = gap(*a, *hero);
    const float yaw = a->yaw * 3.14159265f / 180.0f;
    const float flat =
        std::max(1.0f, std::sqrt((hero->position.x - a->position.x) * (hero->position.x - a->position.x) +
                                 (hero->position.z - a->position.z) * (hero->position.z - a->position.z)));
    const bool facing =
        (std::sin(yaw) * (hero->position.x - a->position.x) + std::cos(yaw) * (hero->position.z - a->position.z)) /
            flat >
        kFacing;

    switch (r.state) {
        case 4:
            if (r.count == 0) {
                play(kAnimShoot);
                r.count = 1;
            } else if (r.count <= 3) {
                if (reached(r.count == 1 ? 43 : r.count == 2 ? 74 : 105)) {
                    shoot(kHomingRecord, kHomingSpeed, true);
                    ++r.count;
                }
            } else if (done) {
                if (away < kClose) {
                    r.next = 5;
                    to(19);
                } else if (facing) {
                    play(kAnimHead);
                    to(6);
                } else {
                    face(*a, hero->position);
                    to(7);
                }
            }
            break;
        case 5:
            if (r.count == 0) {
                stand("dracob");
                play(kAnimLand);
                r.count = 1;
            } else if (done) {
                to(7);
            }
            break;
        case 6:
            if (done) to(7);
            break;
        case 7: {
            if (r.count == 0) play(kAnimSpray);
            if (std::find(std::begin(kSprayAt), std::end(kSprayAt), r.count) != std::end(kSprayAt)) {
                // 0x459f10: geradeaus, so weit wie David entfernt ist, auf seiner Höhe.
                const Vec3 aim = a->position + Vec3{std::sin(yaw) * flat, 0, std::cos(yaw) * flat};
                s_->magic_->enemy_bolt(a->handle, mouth, {aim.x, hero->position.y + kChestHeight, aim.z}, 0,
                                       kSprayRecord, kIceOrb, kSpraySpeed);
            }
            if (++r.count > kSprayAt[std::size(kSprayAt) - 1] && done) to(8);
            break;
        }
        case 8:
            if (r.count == 0) {
                // Klingen wirken, nichts ist gedämpft.
                r.window = true;
                set_stat(*a, 108, kImmune & ~kBlades);
                set_stat(*a, 168, 0);
                set_stat(*a, 116, 0);
                play(kAnimWindow);
            } else if (r.count >= kWindowTicks) {
                close_window();
                if (away < kClose) {
                    r.next = 10;
                    to(19);
                } else {
                    face(*a, hero->position);
                    to(9);
                }
                break;
            } else if (hit && r.window) {
                close_window();
                play(kAnimWindowEnd);
                r.count = kAfterHit;
                break;
            }
            ++r.count;
            break;
        case 9:
            stand("dracofly");
            play(kAnimTakeOff);
            to(10);
            break;
        case 10:
            face(*a, hero->position);
            if (r.count < 6 && r.count % 2 == 0) {
                if (done) play(kAnimAirShot), ++r.count;
            } else if (r.count < 6) {
                if (reached(32)) shoot(kHomingRecord, kHomingSpeed, true), ++r.count;
            } else if (r.count == 6) {
                if (done) stand("dracob"), play(kAnimLand), ++r.count;
            } else if (done) {
                to(11);
            }
            break;
        case 11:
            if (r.count == 0) {
                play(kAnimOpenAir);
                r.window = true;
                set_stat(*a, 168, 0);
                set_stat(*a, 116, ~kImmune);  // Feuer mal 1,81
                r.count = 1;
            } else if (hit) {
                play(kAnimAfterWindow);
                close_window();
                to(12);
            } else if (reached(92)) {
                close_window();
                face(*a, hero->position);
                to(13);
            }
            break;
        case 12:
            if (done) to(14);
            break;
        case 13:
            if (r.count == 0) {
                shoot(kBigRecord, kBigSpeed, true);
                r.count = 1;
            } else if (done) {
                to(14);
            }
            break;
        case 14:
            if (r.count == 0)
                play(kAnimRest), r.count = 1;
            else if (done)
                to(15);
            break;
        case 15:
            stand("dracofly");
            play(kAnimTakeOff);
            to(16);
            break;
        case 16:
            if (done) stand("dracob"), play(kAnimRoar), to(17);
            break;
        case 17:
            if (done) face(*a, hero->position), to(18);
            break;
        case 18:
            if (++r.count > kRestTicks) face(*a, hero->position), to(4);
            break;
        case 19:
            stand("dracofly");
            play(kAnimTakeOff);
            to(20);
            r.count = kHoverFirst;
            break;
        case 20:
            face(*a, hero->position);
            if (!done) break;
            if (away >= kClose) {
                to(r.next);
            } else if (r.count-- <= 0) {
                r.count = kHoverEvery;
                ice_falls((a->position + hero->position) * 0.5f, *a);
            }
            break;
        default:
            break;
    }
}

// Eis zwischen Drache und David: Fläche mit damage.sct Satz 20.
void CombatSystem::ice_falls(const Vec3& at, const Actor& drake) {
    if (!db_ || size_t(kHoverRecord) >= db_->damage_table.size()) return;
    const std::vector<int32_t>& rec = db_->damage_table[size_t(kHoverRecord)];
    const CharStats own = stats(drake);
    const float radius = float(std::max(rec[5], rec[6]));
    const std::vector<int32_t> heroes = hero_list();
    for (const int32_t handle : heroes) {
        const Actor* h = actor(handle);
        const float dx = h->position.x - at.x, dz = h->position.z - at.z;
        if (std::sqrt(dx * dx + dz * dz) > radius) continue;
        DamageInfo d;
        d.source = drake.handle;
        d.amount = rules::area_damage(rec, own, roll());
        d.element = uint32_t(rec[10]);
        take_damage(handle, d);
        // Merker 8 im Satz vereist, aber nur, wenn die Gruppe mehr als einen Helden hat (0x4bb3a0). Gefährten bleiben
        // dann vereist, der geführte Held 150 Takte (0x48cf20).
        Fighter* v = get(handle);
        Actor* va = actor(handle);
        if ((rec[11] & 8) && heroes.size() > 1 && v && va && !va->dead)
            freeze(*v, *va, is_primary(handle) ? s_->tick_ + kFrozenTicks : -1);
    }
}

}  // namespace silver::game
