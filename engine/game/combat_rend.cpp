// Rend in lmetalon/blacjohn (Karte 3583, docs/module-kampf.md, "Rend"). KI-Art 18, Funktion 0x464c90 der
// Original-Exe. Auftritt: Eingabesystem 2, 240 Takte warten, zum Platz 0x6b8850 gehen, Eingabesystem 1, brüllen
// (Animation 129), 360 Takte warten. Danach je nach Abstand Nahkampf (bis 1000, mit der eigenen KI der Engine),
// Spucken (Geschossart 16) oder Ansturm (bis 2200), darüber Spucken. Der Ansturm endet an der Kante des Bodens:
// betäubt nimmt Rend von allem außer Blitz das 1,81-Fache, sonst heilt ihn Blitz und alles andere zählt 0,22.
// Nach drei Spuckern setzt er (nach 300 Takten) drei Mondminen (chartemp.sct 212) um David.
//
// Der Zustand steht in RendRun, die Nummern sind die der Exe. Alle Würfe kommen aus roll(), nicht aus dem
// Generator der Exe.
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

enum : int32_t {
    kStart = 0,
    kWaitHero = 1,
    kTurn = 2,
    kDecide = 5,
    kPrepare = 6,
    kRoar = 7,
    kRun = 8,
    kCharge = 9,
    kStunned = 10,
    kMelee = 11,
    kSpit = 12,
    kSpitting = 13,
    kApproach = 14,
    kCrash = 15,
    kHide = 16,
    kWalkAway = 17,
    kSpitFar = 18,
    kEntryWalk = 20,
    kEntryWait = 21,
};

constexpr int kEnterWait = 240, kRoarWait = 360;
constexpr float kNear = 1000, kFar = 2200;
constexpr int kReload = 300, kSpits = 3, kMaxMines = 3;
constexpr int kSpitFrame = 29, kCutFrame = 90;
constexpr int kSpitRecord = 6, kMineRecord = 44, kMineType = 212, kLightningOrb = 3;
constexpr float kMineRing = 300;
constexpr float kSpitSpeed = 30;   // Geschossart 16
constexpr float kFacing = 0.707f;  // 0x451c70
constexpr int32_t kHeals = 0x8008, kDamped = int32_t(0xffff7ff7u);
constexpr int32_t kSpeedOne = 0x10000, kSpeedStep = 0x1000, kCapStep = 0x4000, kCapMax = 0x20000;
constexpr int kStunTicks = 90, kAccelTicks = 8;
constexpr float kChargeDamage = 100;  // 0x4662b0
// Plätze der Figurenanimationen (gen_anim.sct, in chars/rend/rend.sct überschrieben).
constexpr int kAnimDizzy = 19, kAnimKnockDown = 23, kAnimFall = 64, kAnimStartRun = 101, kAnimRun = 102,
              kAnimRoar = 103, kAnimSpit = 104, kAnimEntry = 129;
const Vec3 kEntrySpot{-4946, -436, -883};  // 0x6b8850
const Vec3 kHideSpots[] = {{-6465, -436, 895},   {-5703, -436, 603},   {-5130, -436, 3},     {-4946, -436, -883},
                           {-4995, -436, -1597}, {-5276, -436, -2278}, {-5862, -436, -2576}, {-6718, -436, -2530}};

float flat(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

Vec3 heading(float yaw) {
    const float r = yaw * 3.14159265f / 180.0f;
    return {std::sin(r), 0, std::cos(r)};
}

}  // namespace

void CombatSystem::rend_bind(Fighter& f, Actor& a) {
    rend_ = {};
    rend_.handle = a.handle;
    f.ai = false;
    f.alarmed = false;
}

bool CombatSystem::rend_busy(int32_t handle) const {
    return rend_.handle == handle && rend_.state != kMelee;
}

bool CombatSystem::rend_stunned(int32_t handle) const {
    return rend_.handle == handle && rend_.state == kStunned;
}

// Läuft der Boden von `from` nach `to` ohne Lücke und Stufe, in Körperbreite (0x466040: zwei Strahlen im Abstand
// des Radius)? Die Prüfung der Schritte ist die der Engine.
bool CombatSystem::floor_clear(const Vec3& from, const Vec3& to, float radius) const {
    if (!s_->room_) return false;
    const float len = flat(from, to);
    if (len < 1) return true;
    const Vec3 side{(to.z - from.z) / len * radius, 0, -(to.x - from.x) / len * radius};
    for (const float sign : {1.0f, -1.0f}) {
        float y = from.y;
        for (int i = 1; float(i) * 40 < len; ++i) {
            const float d = float(i) * 40;
            Vec3 p = from + (to - from) * (d / len) + side * sign, g;
            p.y = y;
            if (!s_->room_->mesh.ground(p, g) || std::fabs(g.y - y) > 40 || flat(p, g) > 1) return false;
            y = g.y;
        }
    }
    return true;
}

std::vector<int32_t> CombatSystem::hero_list() const {
    std::vector<int32_t> out;
    for (const auto& kv : fighters_) {
        const Actor* a = actor(kv.first);
        if (a && !a->dead && !a->gone && list_of(kv.first) == 'h' && !s_->hidden(kv.first)) out.push_back(kv.first);
    }
    return out;
}

int32_t CombatSystem::mines_alive() const {
    int32_t n = 0;
    for (const auto& kv : fighters_) {
        const Actor* a = actor(kv.first);
        if (kv.second.enemy_type == kMineType && a && !a->dead && !a->gone) ++n;
    }
    return n;
}

// Mondminen (0x462a10): sie schweben mit (1 - Rends Leben) * 26 + 10 je Takt auf ihr Ziel zu (0x4667a0).
void CombatSystem::mines_tick() {
    const Actor* hero = s_->primary_actor();
    if (!hero || hero->dead || s_->enemies_paused()) return;
    const Actor* boss = rend_.handle ? actor(rend_.handle) : nullptr;
    const float lost = boss && boss->hp_max > 0 ? 1.0f - float(boss->hp) / float(boss->hp_max) : 0.0f;
    const float speed = lost * 26.0f + 10.0f;
    for (auto& kv : fighters_) {
        if (kv.second.enemy_type != kMineType) continue;
        Actor* a = actor(kv.first);
        if (!a || a->dead || a->gone || kv.second.halted) continue;
        const Vec3 d = hero->position + Vec3{0, kChestHeight, 0} - a->position;
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        const float stop = 60;  // eigene Regel: sie bleibt vor ihm stehen
        if (len > stop) a->position = a->position + d * (std::min(speed, len - stop) / len);
    }
}

// Der Tod einer Mondmine ist ihre Explosion (0x47b310): Flächenschaden aus damage.sct Satz 44.
void CombatSystem::mine_explodes(const Actor& a) {
    if (!db_ || size_t(kMineRecord) >= db_->damage_table.size()) return;
    const std::vector<int32_t>& rec = db_->damage_table[size_t(kMineRecord)];
    const CharStats mine = stats(a);
    const float radius = float(std::max(rec[5], rec[6]));
    // Nur die Heldenliste (eigene Regel: wen die Fläche eines Gegners sonst trifft, ist offen).
    for (const int32_t handle : hero_list()) {
        const Actor* h = actor(handle);
        const Vec3 d = h->position + Vec3{0, kChestHeight, 0} - a.position;
        if (std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) > radius) continue;
        DamageInfo hit;
        hit.source = a.handle;
        hit.amount = rules::area_damage(rec, mine, roll());
        hit.element = uint32_t(rec[10]);
        take_damage(handle, hit);
    }
}

// Ein Takt von Rend nach dem Auftritt: Ziel, Vorrat und die Zustände der Exe.
struct CombatSystem::RendStep {
    CombatSystem& cs;
    Fighter* f;
    Actor* a;
    RendRun& r;
    const int64_t now;
    const Actor* nearest = nullptr;
    const Actor* reachable = nullptr;
    const Actor* t = nullptr;
    int ammo = 0;
    bool facing = false;
    float radius = 0;

    RendStep(CombatSystem& c, Fighter* fighter, Actor* actor, int64_t tick)
        : cs(c), f(fighter), a(actor), r(c.rend_), now(tick) {}

    void mask(uint32_t offset, int32_t v) { cs.set_stat(*a, offset, v); }
    void play(int slot, bool loop) {
        if (!f->info || slot >= int(f->info->anims.move.size())) return;
        const std::string& file = f->info->anims.move[size_t(slot)].file;
        if (const AnimInfo* i = file.empty() ? nullptr : cs.s_->chars_.anim_file(file))
            cs.s_->set_anim(*a, i->path, i->frames, !loop);
    }
    void stop() {
        a->path.clear();
        a->path_index = 0;
        a->engaged = 0;
        f->ai = false;
    }
    // 0x465fe0: alles abbrechen, Masken wie im Grundzustand.
    void reset() {
        stop();
        mask(112, kHeals);
        mask(168, kDamped);
        r.speed = kSpeedOne;
    }
    void to(int32_t state) {
        r.state = state;
        r.since = now;
    }

    // Auftritt; true: der Takt ist damit fertig.
    bool entrance() {
        if (r.state == kStart) {
            r = {};
            r.handle = a->handle;
            mask(112, kHeals);
            mask(168, kDamped);
            cs.s_->input_system_ = 2;
            to(kEntryWait);
            return true;
        }
        if (r.state == kEntryWait) {
            if (now - r.since <= kEnterWait) return true;
            cs.s_->walk_to(*a, kEntrySpot);
            to(kEntryWalk);
            return true;
        }
        if (r.state == kEntryWalk) {
            if (a->moving()) return true;
            cs.s_->input_system_ = 1;
            play(kAnimEntry, false);
            f->alarmed = true;
            to(kWaitHero);
            return true;
        }
        return false;
    }

    // Ziel: der nächste Held der Gruppe, erreichbar vor unerreichbar (0x466680, 0x466660). false: keiner.
    bool choose_target() {
        for (const PartyMember& m : cs.s_->party_) {
            const Actor* h = cs.actor(m.handle);
            if (!h || h->dead || h->gone) continue;
            if (!nearest || gap(*a, *h) < gap(*a, *nearest)) nearest = h;
            if (reachable && gap(*a, *h) >= gap(*a, *reachable)) continue;
            if (cs.s_->room_ && cs.s_->room_->mesh.find_path(a->position, h->position).found) reachable = h;
        }
        const bool free_choice =
            r.state == kWaitHero || r.state == kDecide || r.state == kMelee || r.state == kApproach;
        if (free_choice) {
            r.unreachable = reachable == nullptr;
            if (reachable) r.target = reachable->handle;
        }
        t = r.target ? cs.actor(r.target) : nullptr;
        if (!t || t->dead || t->gone) t = reachable ? reachable : nearest;
        if (!t) return false;
        r.target = t->handle;
        return true;
    }

    // Vorrat an Spuckern, abwechselnd gegen den Helden und als Mine (0x464d.., Zähler 0x1cc bis 0x1dc).
    void reload() {
        const bool spits = r.state != kCrash && r.state != kStunned && r.state != kCharge && r.state != kRun &&
                           r.state != kPrepare && r.state != kRoar;
        if (!spits || (r.mode == 0 ? r.ammo : r.mine_ammo) >= 1 || r.reload-- >= 1) return;
        r.reload = kReload;
        if (r.mode == 0 && cs.mines_alive() <= kMaxMines)
            r.mode = 1, r.mine_ammo = kSpits;
        else
            r.mode = 0, r.ammo = kSpits;
        reset();
        to(kDecide);
    }

    void look_at_target() {
        ammo = r.mode == 0 ? r.ammo : r.mine_ammo;
        const Vec3 look = heading(a->yaw);
        const float away = std::max(1.0f, flat(a->position, t->position));
        facing = (look.x * (t->position.x - a->position.x) + look.z * (t->position.z - a->position.z)) / away > kFacing;
        radius = f->info && f->info->stats.body_radius > 0 ? float(f->info->stats.body_radius) : 60.0f;
    }

    void hide() {
        // Der Platz, von dem aus ein Held am nächsten und frei erreichbar ist, nicht der letzte (0x466530).
        float best = 1e30f;
        int pick = (r.spot + 1) % 8;
        for (int i = 0; i < 8; ++i) {
            if (i == r.spot || flat(kHideSpots[i], t->position) >= best) continue;
            if (!cs.floor_clear(kHideSpots[i], t->position, 0)) continue;
            best = flat(kHideSpots[i], t->position);
            pick = i;
        }
        r.spot = pick;
        reset();
        cs.s_->walk_to(*a, kHideSpots[pick]);
        to(kWalkAway);
    }
    void spit_now() {
        cs.face(*a, t->position);
        play(kAnimSpit, false);
        r.shot = false;
        to(kSpitting);
    }
    void face_or_spit() {
        if (!facing)
            cs.face(*a, t->position);
        else
            spit_now();
    }

    void decide() {
        mask(116, 0);
        mask(168, kDamped);
        if (!facing) {
            if (!a->one_shot) r.back = kDecide, to(kTurn);
            return;
        }
        if (r.unreachable) {
            to(nearest ? kSpitFar : kHide);
        } else {
            const float d = gap(*a, *t);
            if (d <= kNear)
                to(kMelee);
            else if (d <= kFar)
                to(int(cs.roll() * 3) == 1 && ammo > 0 ? kSpit : kRoar);
            else
                to(ammo > 0 ? kSpit : kApproach);
        }
        if (r.state == kRoar || r.state == kSpit || r.state == kSpitFar) stop();
    }

    void spit() {
        if (ammo < 1)
            to(kApproach);
        else if (r.unreachable)
            to(kHide);
        else if (!reachable)
            to(kSpitFar);
        else
            face_or_spit();
    }

    // Ein Punkt 300 um den Helden, zu dem der Boden von ihm aus frei ist (0x4b2db0), und die Mine, die dort
    // erscheinen wird.
    Vec3 mine_spot(const Vec3& from) {
        Vec3 aim = t->position;
        const float start = float(cs.roll() * 360.0);
        for (int i = 0; i < 12; ++i) {
            Vec3 p = t->position + heading(start + float(i) * 30.0f) * kMineRing, g;
            if (!cs.floor_clear(t->position, p, 0) || !cs.s_->room_->mesh.ground(p, g)) continue;
            aim = g;
            break;
        }
        for (int i = 0; i < 4; ++i) {
            if (r.mine_at[i]) continue;
            r.mine_pos[i] = aim + Vec3{0, kChestHeight, 0};
            r.mine_at[i] = now + std::max<int64_t>(1, int64_t(flat(from, aim) / kSpitSpeed));
            break;
        }
        return aim;
    }

    void spitting() {
        if (!a->one_shot) {
            to(ammo != 0 ? (r.unreachable ? kSpitFar : kSpit) : kDecide);
            return;
        }
        if (r.shot || a->frame < float(std::min<int>(kSpitFrame, int(a->anim_frames) - 1))) return;
        r.shot = true;
        const float height =
            f->info && f->info->stats.body_height > 0 ? float(f->info->stats.body_height) : kDefaultHeight;
        const Vec3 from = a->position + Vec3{0, height * 2.0f / 3.0f, 0};
        Vec3 aim = t->position + Vec3{0, kChestHeight, 0};
        if (r.mode == 1)
            aim = mine_spot(from);
        else
            --r.ammo;
        cs.s_->magic_->enemy_bolt(a->handle, from, aim, 0, kSpitRecord, kLightningOrb, int(kSpitSpeed));
    }

    void spit_far() {
        if (!r.unreachable && reachable)
            to(kDecide);
        else if (ammo > 0)
            face_or_spit();
    }

    void walk_away() {
        if (!a->moving()) to(kDecide);
        if (ammo <= 0) return;
        if (!reachable)
            stop(), to(kSpitFar);
        else if (cs.floor_clear(a->position, t->position, radius))
            stop(), to(kDecide);
        else if (int(cs.roll() * 121) == 0)
            stop(), to(kSpit);
    }

    void prepare() {
        // Ein Grad je Takt zum Ziel.
        const float want =
            std::atan2(t->position.x - a->position.x, t->position.z - a->position.z) * 180.0f / 3.14159265f;
        float turn = std::fmod(want - a->yaw + 540.0f, 360.0f) - 180.0f;
        a->yaw += std::max(-1.0f, std::min(1.0f, turn));
        // Unter halbem Leben bricht er das Brüllen bei Bild 90 ab.
        if (a->one_shot && (a->hp * 2 >= a->hp_max || a->frame < float(kCutFrame))) return;
        if (cs.floor_clear(a->position, t->position, radius)) {
            play(kAnimStartRun, false);
            to(kRun);
        } else {
            hide();
        }
    }

    void charge() {
        if (r.accel-- < 0) {
            r.accel = kAccelTicks;
            r.speed = std::min(r.speed + kSpeedStep, r.cap);
        }
        const AnimInfo* run = cs.s_->chars_.anim_file(a->anim);
        const float step = (run && run->root_motion > 0 ? run->root_motion : 20.0f) * float(r.speed) / 65536.0f;
        const Vec3 next = a->position + heading(a->yaw) * step;
        Vec3 g;
        const bool blocked = !cs.floor_clear(a->position, next + heading(a->yaw) * radius, 0) ||
                             !cs.s_->room_->mesh.ground(next, g) || std::fabs(g.y - a->position.y) > 40;
        if (blocked) {
            r.speed = kSpeedOne;
            r.cap = std::min(r.cap + kCapStep, kCapMax);
            r.stun = r.cap * kStunTicks / kSpeedOne;
            play(kAnimFall, false);
            to(kCrash);
            return;
        }
        a->position = g;
        cs.charge_hits(*a, radius);
    }

    void state() {
        switch (r.state) {
            case kWaitHero:
                if (now - r.since > kRoarWait) to(kDecide);
                break;
            case kTurn:
                cs.face(*a, t->position);
                to(r.back);
                break;
            case kDecide:
                decide();
                break;
            case kMelee:
                f->ai = true;
                f->alarmed = true;
                if (gap(*a, *t) > kNear) stop(), to(kDecide);
                break;
            case kApproach:
                if (gap(*a, *t) < kFar && ammo != 0)
                    stop(), to(kDecide);
                else
                    cs.approach(*f, *a, *t, kFar * 0.5f);
                break;
            case kSpit:
                spit();
                break;
            case kSpitting:
                spitting();
                break;
            case kSpitFar:
                spit_far();
                break;
            case kHide:
                if (nearest && !r.unreachable)
                    to(kDecide);
                else
                    hide();
                break;
            case kWalkAway:
                walk_away();
                break;
            case kRoar:
                stop();
                cs.face(*a, t->position);
                play(kAnimRoar, false);
                to(kPrepare);
                break;
            case kPrepare:
                prepare();
                break;
            case kRun:
                if (a->one_shot) break;
                play(kAnimRun, true);
                r.accel = kAccelTicks;
                to(kCharge);
                break;
            case kCharge:
                charge();
                break;
            case kCrash:
                if (a->one_shot) break;
                play(kAnimDizzy, true);
                mask(116, kDamped);
                mask(168, 0);
                r.flinched = false;
                to(kStunned);
                break;
            case kStunned:
                if (r.flinched || r.stun-- < 0) {
                    if (!r.flinched) a->one_shot = false, a->hold = false, play(0, true);
                    to(kDecide);
                }
                break;
            default:
                break;
        }
    }
};

// Die Mine erscheint, wenn der Spucker am Boden ankommt (Merker 0x200000, 0x4739b0). Je neuer Mine sinkt der
// Vorrat (0x4667a0).
void CombatSystem::rend_spawn_mines(float yaw, int64_t now) {
    RendRun& r = rend_;
    for (int i = 0; i < 4; ++i) {
        if (!r.mine_at[i] || now < r.mine_at[i]) continue;
        r.mine_at[i] = 0;
        const int32_t h = spawn_enemy(kMineType, r.mines_made++ % 16, r.mine_pos[i], yaw);
        if (!h) continue;
        --r.mine_ammo;
        if (Fighter* mine = get(h)) mine->ai = false, mine->alarmed = true;
    }
}

void CombatSystem::rend_tick() {
    mines_tick();
    if (!rend_.handle) return;
    Fighter* f = get(rend_.handle);
    Actor* a = actor(rend_.handle);
    if (!f || !a || a->dead) {
        rend_.handle = 0;
        return;
    }
    const int64_t now = s_->tick_;
    rend_spawn_mines(a->yaw, now);
    f = get(rend_.handle);
    a = actor(rend_.handle);
    if (!f || !a) return;
    const int32_t st = rend_.state;
    const bool entrance = st == kStart || st == kEntryWait || st == kEntryWalk;
    if (f->halted || (!entrance && s_->enemies_paused())) return;

    RendStep step(*this, f, a, now);
    if (step.entrance() || !step.choose_target()) return;
    step.reload();
    step.look_at_target();
    step.state();
}

// 0x4662b0: wer in der Bahn steht (Abstand bis zum eigenen Radius plus zweimal dem von Rend), wird umgerissen. Der
// Schaden ist 100, je Stufe des Getroffenen um ein Fünftel gewachsen, 80 % fest plus bis 40 % gewürfelt.
void CombatSystem::charge_hits(const Actor& boss, float radius) {
    for (const int32_t handle : hero_list()) {
        Fighter* v = get(handle);
        Actor* h = actor(handle);
        if (!v || !h || h->dead || v->phase == Phase::Hit) continue;
        const float own = v->info && v->info->stats.body_radius > 0 ? float(v->info->stats.body_radius) : 60.0f;
        if (gap(boss, *h) >= own + radius * 2) continue;
        float base = kChargeDamage;
        for (int level = 1; level < stat(*h, 4); ++level) base += base * 0.2f;
        DamageInfo d;
        d.source = boss.handle;
        d.kind = DamageKind::Melee;  // the ram, not a spell
        d.amount = int(std::lround(float(1 + int(roll() * std::max(1, int(base * 0.4f)))) + base * 0.8f));
        take_damage(handle, d);
        const AnimEntry* e = move_entry(*v, kAnimKnockDown);
        if (const AnimInfo* i = e && !h->dead ? s_->chars_.anim_file(e->file) : nullptr)
            play_combat_anim(*v, *h, i->path, i->frames, Phase::Hit, false);
    }
}

}  // namespace silver::game
