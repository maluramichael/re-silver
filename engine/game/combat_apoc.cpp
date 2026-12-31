// Luftangriffe von apocalypse nach seinem Auftritt (Karte 3583, docs/module-kampf.md, "apocalypse in der Luft"),
// Zustände 0xb bis 0x14 der KI-Funktion 0x4556e0. 200 Takte am Boden, dann hebt er ab: eine Salve auf David, Flug zu
// einem von drei Punkten, zwei Feuergeschosse aus den Händen. Beim ersten, dritten, ... Mal landet er dann, sonst
// fliegt er weiter und lässt dreimal das Loch ausbrechen, das David am nächsten ist. Nach dem zweiten Leben bleibt er
// in der Luft und schießt, bis er fällt. Ein Treffer bricht die laufende Angriffsart ab.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

enum : int32_t {
    kRise = 3,
    kFly = 4,
    kLand = 5,
    kLanding = 6,
    kGroundStart = 11,
    kGround = 12,
    kSalvo = 15,
    kToHoles = 16,
    kHoles = 18,
    kToShoot = 19,
    kShoot = 20,
};

constexpr int kGroundTicks = 200;
constexpr int kSalvoGaps[3][5] = {{5, 10, 8, 15, 0}, {4, 15, 12, 7, 0}, {3, 10, 10, 15, 0}};  // 0x6b8320
constexpr int kSalvoDelay = 60;                      // Effekt misc 17: der Schlag fällt 60 Takte später
constexpr int kSalvoRecord = 53, kHoleRecord = 54;   // damage.sct
constexpr int kBoltRecord = 1, kHandBoltSpeed = 35;  // Geschossart 48
constexpr float kFlySpeed = 32;                      // Wort 1 der Flugbahnen
constexpr int kAnimCast = 13, kAnimTakeOff = 57, kAnimLand = 58, kAnimShoot = 59;
const Vec3 kAir[] = {{1300, -200, -170}, {0, -200, -170}, {-900, -200, -170}};  // 0x6b813c
const Vec3 kGrounds[] = {{1073, 90, 1872}, {357, 90, 2653},   {164, 90, 1959}, {-379, 90, 2699},
                         {-559, 90, 2066}, {-1177, 90, 1754}, {-923, 90, 2734}};  // 0x6b82bc
const Vec3 kHoleSpots[] = {
    {1530, 0, 1485}, {-417, 0, 1512}, {800, 0, 2583}, {-1134, 0, 2355}, {2028, 0, -360}};  // 0x6b835c

}  // namespace

void CombatSystem::apoc_start(Fighter& f, Actor& a, bool second_life) {
    const int count = apoc_.handle == a.handle ? apoc_.count : 0;
    apoc_ = {};
    apoc_.handle = a.handle;
    apoc_.count = count;
    apoc_.second = second_life;
    apoc_.state = second_life ? kToShoot : kGroundStart;
    f.ai = !second_life;
    f.alarmed = true;
}

// Fläche eines Satzes an einem Ort, nur gegen die Heldenliste (eigene Regel).
void CombatSystem::apoc_blast(const Vec3& at, int record, const Actor& boss) {
    if (!db_ || size_t(record) >= db_->damage_table.size()) return;
    const std::vector<int32_t>& rec = db_->damage_table[size_t(record)];
    const CharStats own = stats(boss);
    const float radius = float(std::max(rec[5], rec[6]));
    for (const int32_t handle : hero_list()) {
        const Actor* h = actor(handle);
        const float dx = h->position.x - at.x, dz = h->position.z - at.z;
        if (std::sqrt(dx * dx + dz * dz) > radius) continue;
        DamageInfo d;
        d.source = boss.handle;
        d.amount = rules::area_damage(rec, own, roll());
        d.element = uint32_t(rec[10]);
        take_damage(handle, d);
    }
}

// Ein Takt von apocalypse: Flug, Salve, Schüsse und Löcher als Methoden, der Zustand bleibt in ApocRun.
struct CombatSystem::ApocStep {
    CombatSystem& cs;
    Fighter& f;
    Actor& a;
    ApocRun& r;
    const Actor& hero;
    const int64_t now;
    const bool hit;
    const bool done;

    ApocStep(CombatSystem& c, Fighter& fighter, Actor& actor, const Actor& target, int64_t tick, bool was_hit)
        : cs(c), f(fighter), a(actor), r(c.apoc_), hero(target), now(tick), hit(was_hit), done(!actor.one_shot) {}

    void play(int slot) {
        const AnimEntry* e = cs.move_entry(f, slot);
        if (const AnimInfo* i = e ? cs.s_->chars_.anim_file(e->file) : nullptr)
            cs.s_->set_anim(a, i->path, i->frames, true);
    }
    void stand(bool flying) {
        const AnimInfo* fly = flying && a.set ? cs.s_->chars_.anim(a.set->folder, "apocfly") : nullptr;
        if (fly)
            a.stand_anim = fly->path, a.stand_frames = fly->frames;
        else if (a.set)
            a.stand_anim = a.set->stand, a.stand_frames = a.set->stand_frames;
    }
    bool reached(int frame) const { return done || a.frame >= float(std::min<int>(frame, int(a.anim_frames) - 1)); }
    void to(int32_t state) {
        r.state = state;
        r.sub = 0;
        r.since = now;
    }
    void fly(const Vec3& goal, int32_t next) {
        r.goal = goal;
        r.next = next;
        to(kFly);
    }
    int random(int n) { return std::min(n - 1, int(cs.roll() * n)); }

    void take_off() {
        if (now - r.since < kGroundTicks || f.phase != Phase::Idle || !done) return;
        f.ai = false;
        f.target = 0;
        f.phase = Phase::Idle;
        a.engaged = 0;
        a.path.clear();
        a.path_index = 0;
        stand(true);
        play(kAnimTakeOff);
        r.next = kSalvo;
        to(kRise);
    }

    void fly_on() {
        const Vec3 d = r.goal - a.position;
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (len > 0.5f) cs.face(a, r.goal);
        if (len <= kFlySpeed) {
            a.position = r.goal;
            to(r.next);
        } else {
            a.position = a.position + d * (kFlySpeed / len);
        }
    }

    void salvo() {
        cs.face(a, hero.position);
        if (hit && r.sub < 5) r.sub = 5;
        if (r.sub == 0) {
            play(kAnimCast);
            r.since = now;
            r.index = 0;
            r.sub = 2;
        } else if (r.sub == 2) {
            if (now - r.since < kSalvoGaps[r.set][r.index]) return;
            for (int i = 0; i < 4; ++i) {
                if (r.blast_at[i]) continue;
                r.blast_at[i] = now + kSalvoDelay;
                r.blast_pos[i] = hero.position;
                break;
            }
            r.since = now;
            if (kSalvoGaps[r.set][++r.index] == 0) {
                r.set = (r.set + 1) % 3;
                r.sub = 3;
            }
        } else if (done) {
            to(kToShoot);
        }
    }

    void bolt(float side) {
        const float height =
            f.info && f.info->stats.body_height > 0 ? float(f.info->stats.body_height) : kDefaultHeight;
        const float yaw = a.yaw * 3.14159265f / 180.0f;
        const Vec3 from = a.position + Vec3{std::cos(yaw) * side, height * 0.5f, -std::sin(yaw) * side};
        cs.s_->magic_->enemy_bolt(a.handle, from, hero.position + Vec3{0, kChestHeight, 0}, hero.handle, kBoltRecord, 0,
                                  kHandBoltSpeed);
    }

    void shoot() {
        cs.face(a, hero.position);
        if (hit && r.sub < 6) r.sub = 7;
        if (r.sub == 0) {
            play(kAnimShoot);
            r.sub = 2;
        } else if (r.sub == 2) {
            if (reached(33)) bolt(80), r.sub = 3;
        } else if (r.sub == 3) {
            if (reached(53)) bolt(-80), r.sub = 4;
        } else if (r.sub == 4) {
            if (done) r.since = now, r.sub = 5;
        } else if (r.sub == 5) {
            if (r.second || now - r.since >= 20) r.sub = 6;
        } else if (r.sub == 7) {
            if (done) r.sub = 6;
        } else if (r.second) {
            to(kToShoot);
        } else if (r.count % 2) {
            fly(kGrounds[random(int(std::size(kGrounds)))], kLand);
        } else {
            fly(kAir[random(int(std::size(kAir)))], kToHoles);
        }
    }

    // Das Loch, das dem Helden am nächsten ist.
    int32_t nearest_hole() const {
        int32_t pick = 0;
        for (int i = 1; i < int(std::size(kHoleSpots)); ++i) {
            const Vec3 d = kHoleSpots[i] - hero.position, best = kHoleSpots[pick] - hero.position;
            if (d.x * d.x + d.z * d.z < best.x * best.x + best.z * best.z) pick = i;
        }
        return pick;
    }

    void holes() {
        cs.face(a, hero.position);
        if (hit && r.sub != 4) r.sub = 4;
        if (r.sub == 0) {
            r.hole = nearest_hole();
            play(kAnimCast);
            r.since = now;
            r.sub = 2;
        } else if (r.sub == 2) {
            if (now - r.since <= 5) return;
            cs.apoc_blast(kHoleSpots[r.hole], kHoleRecord, a);
            r.since = now;
            r.sub = 3;
        } else if (r.sub == 3) {
            if (now - r.since >= 15 && done) r.sub = 4;
        } else if (done) {
            if (++r.index < 3)
                r.sub = 0;
            else
                fly(kGrounds[random(int(std::size(kGrounds)))], kLand);
        }
    }

    void state() {
        switch (r.state) {
            case kGroundStart:
                ++r.count;
                f.ai = true;
                to(kGround);
                break;
            case kGround:
                take_off();
                break;
            case kRise:
                a.position.y += 1;
                if (done) to(r.next);
                break;
            case kFly:
                fly_on();
                break;
            case kSalvo:
                salvo();
                break;
            case kToShoot:
                if (!done) break;
                if (r.second)
                    to(kShoot);
                else
                    fly(kAir[random(int(std::size(kAir)))], kShoot);
                break;
            case kShoot:
                shoot();
                break;
            case kToHoles:
                if (!done) break;
                r.index = 0;
                fly(kAir[random(int(std::size(kAir)))], kHoles);
                break;
            case kHoles:
                holes();
                break;
            case kLand:
                play(kAnimLand);
                stand(false);
                to(kLanding);
                break;
            case kLanding:
                cs.face(a, hero.position);
                if (done) to(kGroundStart);
                break;
            default:
                break;
        }
    }
};

void CombatSystem::apoc_tick() {
    if (!apoc_.handle) return;
    Fighter* f = get(apoc_.handle);
    Actor* a = actor(apoc_.handle);
    if (!f || !a || a->dead) {
        apoc_ = {};
        return;
    }
    ApocRun& r = apoc_;
    const bool hit = r.hit;
    r.hit = false;
    const int64_t now = s_->tick_;
    const Actor* hero = s_->primary_actor();
    // Während des zweiten Lebens führt die Auftrittsliste (combat_boss.cpp).
    if (boss_.handle == a->handle || f->halted || s_->enemies_paused() || !hero || hero->dead) return;

    // Gefallene Schläge der Salve.
    for (int i = 0; i < 4; ++i)
        if (r.blast_at[i] && now >= r.blast_at[i]) {
            r.blast_at[i] = 0;
            apoc_blast(r.blast_pos[i], kSalvoRecord, *a);
        }

    ApocStep(*this, *f, *a, *hero, now, hit).state();
}

}  // namespace silver::game
