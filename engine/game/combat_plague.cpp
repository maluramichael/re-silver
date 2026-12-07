// fplguebos in haven/pathend (Karte 3583, docs/module-kampf.md, "fplguebos"). KI-Art 12, Funktion 0x4644d0: er ruft
// drei Wellen seiner Männer (die Programme aus 262, Verhaltensmodul 3 = ein eigener Gegnergenerator, 0x466eb0) und
// springt weg, solange eine Welle noch kommt und ihm ein Held näher als 850 ist oder ein Geschoss auf ihn zufliegt.
// Nach der dritten Welle greift er selbst an (die KI der Engine).
#include <algorithm>
#include <cmath>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/generators.h"
#include "script/vm.h"

namespace silver::game {
namespace {

enum : int32_t { kWaiting = 1, kNextWave = 2, kWatch = 5, kJump = 8, kJumping = 9 };

constexpr float kNear = 850;
constexpr int kVanishTicks = 80, kMaxPoints = 64;
constexpr int kAnimSummon = 91, kAnimVanish = 26;

}  // namespace

// 262 an das Verhaltensmodul 2: Felder 0 bis 2 die Wellenprogramme, 5 die Zahl der Sprungplätze, 6 ihre Liste.
bool CombatSystem::plague_param(Fighter& f, int32_t key, int32_t value) {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    if (!e || e->ai_kind != 12) return false;
    if (plague_.handle != f.handle) {
        plague_ = {};
        plague_.handle = f.handle;
        plague_.state = kWaiting;
    }
    if (key >= 0 && key <= 2) plague_.lists[key] = value;
    if (key == 5) plague_.count = std::min<int32_t>(value, kMaxPoints);
    // Die Plätze gleich lesen (Wörter x, y, z im Datenbereich des Raumskripts).
    if (key == 6) {
        plague_.points.clear();
        for (int i = 0; i < plague_.count; ++i) {
            Vec3 at;
            const int32_t ptr = value + i * 12;
            if (!s_->vm_->is_data_address(ptr)) break;
            at = {float(s_->vm_->read_word(ptr, 0)), float(s_->vm_->read_word(ptr, 1)),
                  float(s_->vm_->read_word(ptr, 2))};
            plague_.points.push_back(at);
        }
    }
    return true;
}

bool CombatSystem::plague_busy(int32_t handle) const {
    return plague_.handle == handle && plague_.wave <= 3;
}

bool CombatSystem::plague_untouchable(int32_t handle) const {
    return plague_.handle == handle && plague_.state == kJumping;
}

void CombatSystem::plague_tick() {
    if (!plague_.handle) return;
    Fighter* f = get(plague_.handle);
    Actor* a = actor(plague_.handle);
    if (!f || !a || a->dead) {
        plague_ = {};
        return;
    }
    PlagueRun& r = plague_;
    const Actor* hero = s_->primary_actor();
    if (f->halted || s_->enemies_paused() || !hero || hero->dead) return;

    auto play = [&](int slot) {
        if (!f->info || slot >= int(f->info->anims.move.size())) return;
        const std::string& file = f->info->anims.move[size_t(slot)].file;
        if (const AnimInfo* i = file.empty() ? nullptr : s_->chars_.anim_file(file))
            s_->set_anim(*a, i->path, i->frames, true);
    };
    bool near = shot_incoming(*a);
    for (const int32_t handle : hero_list()) near = near || gap(*a, *actor(handle)) < kNear;
    // Modul 3 ruht erst, wenn die Welle erschienen und tot ist (0x4c67d0).
    const bool summoning = r.generator && !s_->generators().finished(r.generator);

    switch (r.state) {
        case kWaiting:
            if (!r.lists[0] || !r.lists[1] || !r.lists[2] || r.points.empty()) break;
            // Blitz zählt bei ihm 0,22, und er zuckt nur auf Drehhiebe.
            set_stat(*a, 168, stat(*a, 168) | 8);
            // Das Skript legt ihn auf y = 1420 an, der Boden liegt bei -62 (an den Daten gemessen). 151 stellt nur
            // nahe Böden zu; er selbst läuft vorher nie, also hier auf den Boden stellen (Annahme: er fällt).
            if (Vec3 ground; s_->room_->mesh.ground(a->position, ground)) a->position = ground;
            r.state = kNextWave;
            break;
        case kNextWave:
            if (r.wave < 3) {
                r.generator = s_->generators().run_enemy(r.lists[r.wave], 0);
                ++r.wave;
                f->ai = false;
                f->alarmed = true;
                a->engaged = 0;
                a->path.clear();
                a->path_index = 0;
                face(*a, hero->position);
                play(kAnimSummon);
            } else {
                r.wave = 4;
                f->ai = true;
                f->alarmed = true;
            }
            r.state = kWatch;
            break;
        case kWatch:
            if (r.wave > 3) break;
            if (!a->one_shot) face(*a, hero->position);
            if (!near || a->one_shot) break;
            r.state = summoning ? kJump : kNextWave;
            break;
        case kJump:
            play(kAnimVanish);
            r.since = s_->tick_;
            r.state = kJumping;
            break;
        case kJumping:
            if (s_->tick_ - r.since == kVanishTicks) {
                // Der Platz, dessen nächster Held am weitesten weg ist (0x464b50); die Höhe bleibt.
                Vec3 best = a->position;
                float best_d = 0;
                for (const Vec3& p : r.points) {
                    float nearest = 1e9f;
                    for (const int32_t handle : hero_list()) {
                        const Vec3 d = actor(handle)->position - p;
                        nearest = std::min(nearest, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z));
                    }
                    if (nearest > best_d) best_d = nearest, best = p;
                }
                a->position = {best.x, a->position.y, best.z};
                a->yaw = a->yaw >= 0 ? a->yaw - 180 : a->yaw + 180;
            }
            if (s_->tick_ - r.since >= kVanishTicks && !a->one_shot) r.state = kWatch;
            break;
        default:
            break;
    }
}

}  // namespace silver::game
