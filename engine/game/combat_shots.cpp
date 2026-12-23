// Pfeile und Wurfwaffen als fliegende Geschosse, wie die Exe (GOG 1.23): angelegt in 0x475eb0, je Takt 0x4770e0,
// Treffer an Figuren 0x474f40/0x478050, an Flächen 0x492930. docs/module-kampf.md, "Geschosse".
#include <algorithm>
#include <cmath>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "game/magic_items.h"

namespace silver::game {

namespace {

// Geschossart je Fernwaffe (Wort 13 der item_table, 0x4815c0 und 0x481b60) und ihre Zeile der Tabelle 0x6b9698
// (je 72 Byte): +4 Länge, +8 Weg je Takt, +0x38 Bahn (0 gerade, 1 Bogen, 4 Glaive), +0x24 Satz in damage.sct.
// Letzte Spalte: Tabelle 0x6ba890 nach Geschossart, 0 = der Getroffene zuckt nicht und läuft weiter.
// Belegt an der Exe. Die Rückkehr der Glaive (Bahn 4) ist nicht nachgebaut, sie fliegt gerade.
constexpr ShotKind kShotKinds[] = {
    {32, 1, 40, 45, 31, 0x10000, -1, true, false, true},     // Schleuder (CATAPULT)
    {34, 2, 40, 35, 32, 0x200000, -1, false, false, true},   // Messer
    {36, 3, 80, 45, 33, 0x20000, -1, true, false, true},     // Kurzbogen
    {38, 4, 80, 60, 34, 0x20000, -1, true, false, true},     // Langbogen
    {40, 28, 40, 45, 36, 0x200000, -1, false, false, true},  // Äxte
    {42, 29, 40, 20, 40, 1, -1, true, true, true},           // Bomben
    {44, 5, 80, 60, 35, 1, -1, true, false, true},           // Feuerbogen
    {46, 31, 40, 45, 38, 0x200000, -1, false, true, true},   // Glaive
    // Charged shots (0x481400): straight ice from 73 and the hammer 100, homing fire from 74, homing lightning from 75.
    {48, 7, 40, 35, 39, 2, 1, false, true, false, false},
    {50, 8, 40, 25, 65, 1, 0, false, true, false, true},
    {52, 9, 40, 30, 66, 8, 3, false, true, false, true},
    {65536, 44, 40, 30, 44, 1, -1, false, true, false},  // Mondmine
    {196608, 46, 40, 30, 68, 1, -1, true, true, false},  // Zahn (fdeath)
};

// Gravitation je Takt (0x4770e0, Bahn 1) und der halbe Schritt beim Abschuss (0x475eb0).
constexpr float kArcGravity = 0.5f;
constexpr float kArcStart = 0.25f;
constexpr int kOwnerSafeTicks = 20;  // so lange trifft ein Geschoss seinen Schützen nicht (0x474f40)
constexpr int kShotMaxTicks = 300;   // eigene Regel: Notbremse, die Exe verwirft Geschosse außerhalb des Raumrasters
constexpr float kOutside = 500;      // eigene Regel: so weit außerhalb der Raumhülle ist es weg

Vec3 unit(const Vec3& v) {
    const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return len > 1e-6f ? v * (1.0f / len) : Vec3{0, 0, 1};
}

}  // namespace

const ShotKind* shot_kind(int32_t weapon_code) {
    for (const ShotKind& k : kShotKinds)
        if (k.code == weapon_code) return &k;
    return nullptr;
}

// Abschussgeschwindigkeit: gerade auf den Punkt, oder im Bogen mit der Steigung aus 0x4747d0 (45 Grad, wenn der
// Punkt zu weit ist).
Vec3 shot_velocity(const ShotKind& k, const Vec3& from, const Vec3& to) {
    const Vec3 d = to - from;
    if (!k.arc) return unit(d) * k.speed;
    const float flat = std::sqrt(d.x * d.x + d.z * d.z);
    const float range = std::sqrt(flat * flat + d.y * d.y);
    float angle = 0.7853981f;
    if (range > 1e-3f) {
        const float v = (kArcGravity / (k.speed * k.speed) * flat * flat + d.y) / range;
        if (std::fabs(v) <= 1.0f) angle = (std::asin(v) + std::atan2(d.y, flat)) * 0.5f;
    }
    const Vec3 side = unit({d.x, 0, d.z});
    const float c = std::cos(angle) * k.speed;
    return {side.x * c, std::sin(angle) * k.speed - kArcStart, side.z * c};
}

float CombatSystem::body_height_of(int32_t handle) const {
    const Fighter* f = fighter(handle);
    return f && f->info && f->info->stats.body_height > 0 ? float(f->info->stats.body_height) : kDefaultHeight;
}

void CombatSystem::release_shot(Fighter& f, Actor& a) {
    const int item = f.charged >= 0 ? f.charged : f.ranged;
    f.charged = -1;
    const ItemInfo* w = db_ && item >= 0 ? db_->item(item) : nullptr;
    const ShotKind* k = w ? shot_kind(w->icon_value) : nullptr;
    if (!k) return;
    Shot s;
    s.handle = next_shot_++;
    s.shooter = a.handle;
    s.forced = f.forced;
    s.item = item;
    s.target = k->homing && !f.has_aim ? f.victim : 0;
    s.foe = list_of(a.handle) == 'f';
    s.stats = stats(a);
    s.start = s_->tick_;
    // Die Exe startet am Knoten der Waffe; hier auf zwei Dritteln der Körperhöhe (eigene Näherung).
    s.pos = a.position + Vec3{0, body_height_of(a.handle) * 2.0f / 3.0f, 0};
    Vec3 aim = f.aim;
    if (!f.has_aim) {
        if (const Actor* t = f.victim ? actor(f.victim) : nullptr) {
            aim = t->position + Vec3{0, body_height_of(f.victim) * 0.5f, 0};  // Exe: Rumpfknoten des Ziels
        } else {
            const float rad = a.yaw * 3.14159265f / 180.0f;
            aim = s.pos + Vec3{std::sin(rad), 0, std::cos(rad)} * kRangedReach;
        }
    }
    s.vel = shot_velocity(*k, s.pos, aim);
    if (k->orb >= 0) s_->magic().shot_leaves(k->orb, s.pos);
    shots_.push_back(s);
}

// Wen das Geschoss auf diesem Stück trifft (0x474c90, 0x478050): Schützen der Gruppe und Neutrale treffen Gegner und
// Neutrale, Gegner alle drei Listen. Körper aus Radius und Höhe der Figurenwerte gegen das geflogene Stück.
int32_t CombatSystem::shot_target(const Shot& s, const ShotKind& k, const Vec3& before) const {
    const float half = k.length * 0.5f;
    for (const auto& kv : fighters_) {
        const Actor* t = actor(kv.first);
        if (!t || t->dead || t->gone || s_->hidden(kv.first)) continue;
        if (kv.first == s.shooter && s_->tick_ - s.start < kOwnerSafeTicks) continue;
        const char list = list_of(kv.first);
        const bool listed = list == 'f' || list == 'n' || (s.foe && list == 'h');
        if (!listed && kv.first != s.forced) continue;
        const float r =
            kv.second.info && kv.second.info->stats.body_radius > 0 ? float(kv.second.info->stats.body_radius) : 60.0f;
        const float low = std::min(before.y, s.pos.y) - half, high = std::max(before.y, s.pos.y) + half;
        if (low > t->position.y + body_height_of(kv.first) || high < t->position.y) continue;
        const float dx = t->position.x - s.pos.x, dz = t->position.z - s.pos.z;
        if (dx * dx + dz * dz < (half + r) * (half + r)) return kv.first;
    }
    return 0;
}

void CombatSystem::shot_hits(const Shot& s, const ShotKind& k, int32_t target) {
    Fighter* v = get(target);
    Actor* va = actor(target);
    if (!v || !va) return;
    const Vec3 from = va->position - Vec3{s.vel.x, 0, s.vel.z} * 10.0f;  // Richtung für den Schild
    // Schaden wie die Exe (rules::shot_damage): Satz der Geschossart, Werte des Schützen beim Abschuss, Stufengrenze
    // der Waffe (Wort 21), keine Rüstung.
    const ItemInfo* w = db_->item(s.item);
    const Fighter* shooter = fighter(s.shooter);
    const int base_ranged =
        shooter && shooter->info && shooter->info->has_stats ? shooter->info->stats.ranged : s.stats.ranged;
    int damage = size_t(k.record) < db_->damage_table.size()
                     ? rules::shot_damage(db_->damage_table[size_t(k.record)], k.orb >= 0, s.stats, s.foe, roll(),
                                          base_ranged, w ? w->value_b : 0)
                     : 0;
    if (k.orb >= 0) {
        s_->magic().shot_lands(k.orb, s.pos);
        if (magic_items::spell_proof(*s_, target)) return;
    }
    const bool no_record = damage <= 0;  // Mondmine, Zahn: eigene Regel, mit Rüstung (rules.h)
    if (no_record) damage = rules::ranged_damage(s.stats, 6, roll());
    apply_hit(*v, *va, s.shooter, from, damage, 0, k.stagger, no_record, k.element, k.physical);
    if (k.orb < 0) play("arrflesh", *va);
}

void CombatSystem::shots_tick() {
    if (shots_.empty() || !s_->has_room()) return;
    const RoomGeometry& g = s_->room().data.geometry;
    std::vector<Shot> keep;
    for (Shot s : shots_) {
        const ItemInfo* w = db_ ? db_->item(s.item) : nullptr;
        const ShotKind* k = w ? shot_kind(w->icon_value) : nullptr;
        if (!k) continue;
        const Vec3 before = s.pos;
        if (k->arc) s.vel.y -= kArcGravity;
        home_shot(s, *k);
        s.pos = s.pos + s.vel;
        if (const int32_t t = shot_target(s, *k, before)) {
            shot_hits(s, *k, t);
            continue;
        }
        const Vec3 half = unit(s.vel) * (k->length * 0.5f);
        if (s_->strike_along(before - half, s.pos + half)) {  // endet an der ersten Fläche
            if (k->orb >= 0) s_->magic().shot_lands(k->orb, before);
            continue;
        }
        const bool outside = s.pos.x < g.min[0] - kOutside || s.pos.x > g.max[0] + kOutside ||
                             s.pos.y < g.min[1] - kOutside || s.pos.z < g.min[2] - kOutside ||
                             s.pos.z > g.max[2] + kOutside;
        if (outside || s_->tick_ - s.start > kShotMaxTicks) continue;
        keep.push_back(s);
    }
    shots_.swap(keep);
}

}  // namespace silver::game
