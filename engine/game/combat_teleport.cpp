// Verhaltensart 14 (docs/module-kampf.md, "Springende Gegner", Karte 3583): Flayer, Betrachter, Fuge, tote Königin und
// Silver. In der Exe die KI-Funktion 0x469ea0 neben den übrigen Verhaltensmodulen: die Figur kämpft wie sonst und
// springt dazwischen auf einen von festen Plätzen, die das Raumskript mit 262(Figur, 2, 1, Liste) und
// (Figur, 2, 3, Anzahl) setzt. Ohne Liste bleibt die Funktion im Wartezustand 1: so ist es bei Silver
// (palace/s_throne setzt keine, seine Sprünge macht Skript 19 selbst).
// Belegt an der Exe:
//   - Unverwundbar im Sprung: die Schadensfunktion 0x4bb3a0 kehrt bei Merker 0x800000 sofort zurück.
//   - Werte aus chartemp.sct (Paare hinter ai_kind und 2) in die Felder des Moduls (0x452470): 6 Abstand (Vorgabe
//     1000), 7 Wahrscheinlichkeit in Prozent (0), 9 Pause zwischen zwei Prüfungen (60), 11 = 1: mit Animation (1).
//   - Erste Prüfung nach 60 Takten, mit einem Ziel. Ist es näher als der Abstand oder fliegt ein Geschoss auf die
//     Figur zu (0x489a90: das nächste Geschoss, Flugrichtung höchstens 10 Grad daneben), springt sie mit der
//     Wahrscheinlichkeit (Zufall 0 bis 99, 0x4da200), wenn sie das Ziel vor sich hat (0x451c70: Skalarprodukt über
//     0,707), sonst dreht sie sich erst hin.
//   - Sprung: andere Module aus, unverwundbar (Merker 0x8800000), Animation 142, dann versetzt, Animation 141. Platz:
//     der, dessen nächster Held am weitesten weg ist (0x46a550). Nächste Prüfung 80 Takte nach dem Sprung.
// Vermutet: der Abstand in der Prüfung ist der zwischen den Figuren im Raum; die Liste 0x7f0510 sind die Helden
// (erschlossen); nur Geschosse der Helden zählen (die Exe filtert nach zwei Merkern der Figur); die Exe wartet auch
// auf das Ende ihres Effekts, dessen Länge nicht ermittelt ist: mit Animation zählt hier nur sie, ohne Animation
// (Betrachter) dauert jede Hälfte 20 Takte.
// Abweichungen: die Exe zählt jede Pause einen Takt länger (61, Pause + 1, 81); dass in Zwischenszene und Dialog
// nicht gesprungen wird, ist eigene Wahl wie bei der übrigen KI.
// Nicht gebaut: die Effekte (Felder 4 und 5).
#include <algorithm>
#include <cmath>

#include "game/combat.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/magic.h"

namespace silver::game {
namespace {

constexpr int kAiTeleport = 14;
constexpr int kAnimAppear = 141, kAnimVanish = 142;
constexpr int kFirstWait = 60, kWaitAfterJump = 80;
constexpr int kPlainTicks = 20;  // ohne Animation (vermutet)
constexpr int kMaxPoints = 64;
constexpr float kFacingDot = 0.707f;
constexpr float kShotDot = 0.9848f;  // cos 10 Grad

struct TeleportParams {
    int distance = 1000, chance = 0, period = 60, animated = 1;
};

TeleportParams params_of(const EnemyType& e) {
    TeleportParams p;
    for (size_t i = 2; i + 1 < e.ai.size() && e.ai[i] != -1; i += 2) {
        const int v = e.ai[i + 1];
        if (e.ai[i] == 6) p.distance = v;
        if (e.ai[i] == 7) p.chance = v;
        if (e.ai[i] == 9) p.period = v;
        if (e.ai[i] == 11) p.animated = v;
    }
    return p;
}

float dot_xz(const Vec3& dir, const Vec3& to) {
    const float a = std::sqrt(dir.x * dir.x + dir.z * dir.z), b = std::sqrt(to.x * to.x + to.z * to.z);
    return a > 0.001f && b > 0.001f ? (dir.x * to.x + dir.z * to.z) / (a * b) : 0;
}

}  // namespace

bool CombatSystem::teleporting(const Fighter& f) const {
    return f.tele_state == 7 || f.tele_state == 9;
}

bool CombatSystem::teleport_param(Fighter& f, int32_t key, int32_t value) {
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    if (!e || e->ai_kind != kAiTeleport || (key != 1 && key != 3)) return false;
    if (key == 1) {
        f.tele_list = value;
        return true;
    }
    f.tele_points.clear();
    for (int i = 0; i < std::min<int32_t>(value, kMaxPoints); ++i) {
        Vec3 p;
        if (!s_->api_->resolve_pos(f.tele_list + i * 12, p)) break;
        f.tele_points.push_back(p);
    }
    return true;
}

// Nur die Helden zählen für den Platz (Liste 0x7f0510).
Vec3 CombatSystem::teleport_destination(const Fighter& f) const {
    Vec3 best = f.tele_points.front();
    float best_d = 0;
    for (const Vec3& p : f.tele_points) {
        float nearest = 1e9f;
        for (const auto& kv : s_->actors_) {
            const Actor& h = kv.second;
            if (!h.hero || h.dead || h.gone) continue;
            const Vec3 d = h.position - p;
            nearest = std::min(nearest, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z));
        }
        if (nearest > best_d) best_d = nearest, best = p;
    }
    return best;
}

bool CombatSystem::shot_incoming(const Actor& a) const {
    float best = 1e9f;
    bool heading = false;
    auto look = [&](const Vec3& pos, const Vec3& dir) {
        const Vec3 v = pos - a.position;
        const float d = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        if (d < best) best = d, heading = dot_xz(dir, a.position - pos) > kShotDot;
    };
    for (const Shot& s : shots_)
        if (!s.foe) look(s.pos, s.vel);
    for (const Projectile& p : s_->magic_->projectiles()) {
        const Actor* c = actor(p.caster);
        if (!c || !c->hero) continue;
        const Actor* t = p.target ? actor(p.target) : nullptr;
        look(p.pos, (t ? t->position : p.dest) - p.pos);
    }
    return heading;
}

void CombatSystem::teleport_tick(Fighter& f, Actor& a) {
    if (f.tele_points.empty() || a.dead || a.gone) return;
    const EnemyType* e = db_ && f.enemy_type >= 0 ? db_->enemy(f.enemy_type) : nullptr;
    if (!e) return;
    const TeleportParams p = params_of(*e);
    const Actor* t = f.target ? actor(f.target) : nullptr;
    if (t && (t->dead || t->gone)) t = nullptr;
    // Nicht über move_entry: die Exe spielt hier auch bei Ungeheuern den Platz aus gen_anim (0x48b690).
    auto start_anim = [&](int slot) {
        if (p.animated != 1 || !f.info || slot >= int(f.info->anims.move.size())) return;
        const std::string& file = f.info->anims.move[size_t(slot)].file;
        if (const AnimInfo* info = file.empty() ? nullptr : s_->chars_.anim_file(file))
            s_->set_anim(a, info->path, info->frames, true);
    };
    auto done = [&]() { return p.animated == 1 ? !a.one_shot : s_->tick_ - f.tele_since >= kPlainTicks; };
    switch (f.tele_state) {
        case 6:  // wartet, bis sie frei ist; die übrige KI beginnt solange nichts Neues
            if (f.phase != Phase::Idle) break;
            a.path.clear();
            a.path_index = 0;
            a.engaged = 0;
            f.tele_to = teleport_destination(f);
            f.tele_since = s_->tick_;
            f.tele_wait = kWaitAfterJump;
            f.tele_state = 7;
            start_anim(kAnimVanish);
            break;
        case 7:
            if (!done()) break;
            a.position = f.tele_to;
            start_anim(kAnimAppear);
            f.tele_since = s_->tick_;
            f.tele_state = 9;
            break;
        case 9:
            if (t) face(a, t->position);
            if (done()) f.tele_state = 3;
            break;
        default: {
            if (!f.ai || f.halted || !t) break;
            if (f.tele_state != 3) {
                f.tele_state = 3;
                f.tele_wait = kFirstWait;
            }
            if (--f.tele_wait >= 1) break;
            f.tele_wait = p.period;
            if (gap(a, *t) >= float(p.distance) && !shot_incoming(a)) break;
            if (int(roll() * 100) >= p.chance) break;
            const float r = a.yaw * 3.14159265f / 180.0f;
            if (dot_xz({std::sin(r), 0, std::cos(r)}, t->position - a.position) <= kFacingDot) {
                face(a, t->position);
                break;
            }
            f.tele_state = 6;
            break;
        }
    }
}

}  // namespace silver::game
