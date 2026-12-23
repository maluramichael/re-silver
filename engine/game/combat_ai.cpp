// Gegner-KI und mitkämpfende Gefährten (docs/module-kampf.md, Abschnitt KI). Grundverhalten: wahrnehmen, nähern,
// angreifen, abwehren, zurückweichen. Was die Skripte vorgeben, hat Vorrang: char_attack (199) setzt ein festes Ziel,
// fn_1(x, -1) und freeze_enemy (72) halten eine Figur an, fn_2 lässt sie los, fn_214 beendet den Angriff, und
// solange eine Skriptanimation läuft oder die Figur durch einen Ausgang geht, entscheidet die KI nichts.
#include <algorithm>
#include <cmath>
#include <limits>

#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / kPi;
}

float radius_of(const Fighter* f) {
    if (f && f->info && f->info->width > 0) return std::max(30.0f, std::max(f->info->width, f->info->depth) * 0.5f);
    return 50.0f;
}

// Eigene Regel je Angriffslust (Gegnertyp, Schlüssel 7 in chartemp.sct): Pause nach einem eigenen Angriff in Takten,
// Rückzug unter diesem Anteil der Lebenspunkte (-1 nie). Defence comes from the parry roll (combat_parry.cpp).
struct Profile {
    int delay;
    double retreat_below;
};

Profile profile_for(int ai_level) {
    switch (ai_level) {
        case 0:
            return {4, -1};  // bezerk: ohne Pause, weicht nie
        case 1:
            return {8, -1};  // heroic
        case 3:
            return {14, 0.3};  // devious
        case 4:
            return {20, 0.5};  // cowardly: flieht früh
        default:
            return {12, 0.2};  // grunt
    }
}

}  // namespace

int32_t CombatSystem::choose_target(const Fighter& f, const Actor& a) const {
    if (f.forced) {
        const Actor* t = actor(f.forced);
        if (t && !t->dead && !t->gone) return f.forced;
    }
    if (!f.ai) return 0;
    const Side me = side(a.handle);
    if (me == Side::Neutral) return 0;
    // Das bisherige Ziel behalten, solange es lebt und feindlich ist (kein Hin und Her).
    if (f.target) {
        const Actor* t = actor(f.target);
        if (t && !t->dead && !t->gone && hostile(a.handle, f.target)) return f.target;
    }
    float range = me == Side::Foe ? kPerceive : kCompanionPerceive;
    if ((me == Side::Foe && f.alarmed) || is_golem(a.handle))
        range = 1e9f;  // freigelassen oder getroffen: sucht im ganzen Raum
    return nearest_hostile(a.handle, range, 0, me == Side::Hero);
}

bool CombatSystem::in_reach(const Actor& a, const Actor& t) const {
    return gap(a, t) <= (melee_reach(a.handle) + radius_of(fighter(t.handle))) * 0.95f;
}

void CombatSystem::approach(Fighter& f, Actor& a, const Actor& t, float keep) {
    const int64_t now = s_->tick_;
    if (!a.path.empty() && now < f.repath_at) return;
    const float d = dist_xz(a.position, t.position);
    const float dy = t.position.y - a.position.y;
    Vec3 goal = t.position;
    // keep ist ein Abstand im Raum: am Hang bleibt in der Ebene weniger davon übrig.
    keep = std::sqrt(std::max(0.0f, keep * keep - dy * dy));
    // Steht das Ziel auf einer anderen Ebene (rain/overarch: unter dem Torbogen), liegt ein Punkt auf der geraden Linie
    // auf dem falschen Boden und der Nahkämpfer bliebe oben stehen: dann der Weg zum Ziel selbst.
    const float limit = melee_reach(a.handle) + radius_of(fighter(t.handle));
    if (d > 1 && (keep > limit || height_overlap(a, t))) {
        const float k = std::max(0.0f, d - keep) / d;
        goal = a.position + (t.position - a.position) * k;
    }
    a.running = d > 600;  // eigene Wahl: weite Wege laufen
    // Schwebt das Ziel (der Feuerdämon über dem Becken: der Boden darunter liegt weit tiefer), führt die gerade Linie
    // zu keinem Platz in Reichweite: dann rundum den Platz mit dem kürzesten Weg nehmen (eigene Regel, Karte 3502).
    const int under = s_->room_ ? s_->room_->mesh.floor_at(t.position.x, t.position.z, t.position.y) : -1;
    const bool floats =
        s_->room_ &&
        (under < 0 || std::fabs(s_->room_->mesh.height_at(under, t.position.x, t.position.z) - t.position.y) > 100);
    const bool walked = s_->walk_to(a, goal);
    if (floats && (!walked || a.path.empty() || dist_xz(a.path.back(), t.position) > limit)) {
        Vec3 best;
        float length = std::numeric_limits<float>::max();
        for (float ring : {0.95f, 0.75f, 0.55f})
            for (int i = 0; i < 24 && s_->room_; ++i) {
                const float angle = float(i) * kPi / 12.0f;
                const Vec3 p{t.position.x + std::sin(angle) * limit * ring, a.position.y,
                             t.position.z + std::cos(angle) * limit * ring};
                const NavPath way = s_->room_->mesh.find_path(a.position, p);
                const Vec3 off = way.points.empty() ? Vec3() : way.points.back() - t.position;
                if (way.found && !way.points.empty() && way.length < length &&
                    std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z) <= limit)
                    best = way.points.back(), length = way.length;
            }
        if (length < std::numeric_limits<float>::max())
            s_->walk_to(a, best);
        else if (a.path.empty())
            s_->walk_to(a, t.position);
    } else if (!walked) {
        s_->walk_to(a, t.position);
    }
    f.repath_at = now + 10;
}

void CombatSystem::update_player(Fighter& f, Actor& a) {
    a.engaged = 0;
    f.turn = 0;  // the player waits for nobody, and nobody for him
    if (!f.pending_action) return;
    const int64_t now = s_->tick_;
    const Actor* t = actor(f.pending_target);
    if (!t || t->dead || now > f.pending_until) {
        f.pending_action = 0;
        return;
    }
    // Der Spieler hat einen anderen Weg befohlen: Angriff verwerfen.
    if (!a.path.empty() && dist_xz(a.path.back(), t->position) > melee_reach(a.handle) * 2 + 200) {
        f.pending_action = 0;
        return;
    }
    if (f.phase != Phase::Idle) return;
    // Nur zuschlagen, wenn auch die Höhe passt, sonst geht jeder Hieb ins Leere: erst den Weg auf die Ebene des Ziels.
    if (gap(a, *t) - radius_of(fighter(t->handle)) <= melee_reach(a.handle) && height_overlap(a, *t)) {
        const int action = f.pending_action;
        const int32_t target = f.pending_target;
        f.pending_action = 0;
        a.path.clear();
        a.path_index = 0;
        start_attack(f, a, code_for_action(f, a, action, target, false, Vec3()), target, true, t->position);
        return;
    }
    approach(f, a, *t, melee_reach(a.handle) * 0.8f);
}

void CombatSystem::think(Fighter& f, Actor& a) {
    const int64_t now = s_->tick_;
    if ((f.phase != Phase::Idle && f.phase != Phase::Shield) || f.parry_at > 0) return;
    if (a.pending_exit >= 0) return;
    if (a.one_shot && f.phase == Phase::Idle) return;  // Skriptanimation läuft
    if (now < f.retreat_until) return;                 // weicht gerade zurück

    const int32_t tgt = choose_target(f, a);
    if (!tgt) {
        if (a.engaged) {
            a.engaged = 0;
            a.path.clear();
            a.path_index = 0;
        }
        f.target = 0;
        f.turn = 0;
        f.circling.state = Circling::Off;
        return;
    }
    const Actor* t = actor(tgt);
    if (!t) return;
    if (!f.alarmed && side(a.handle) == Side::Foe) f.alarmed = true;  // hat einen Helden bemerkt
    a.engaged = tgt;
    if (f.target != tgt) f.asked = f.guard = false, f.turn = 0;
    f.target = tgt;
    const Profile p = profile_for(f.ai_level);
    const float d = dist_xz(a.position, t->position);

    // Rückzug bei wenig Lebenspunkten (nur Feinde; Gefährten kämpfen bis zuletzt).
    if (side(a.handle) == Side::Foe && p.retreat_below > 0 && a.hp_max > 0 && !f.forced &&
        double(a.hp) / double(a.hp_max) < p.retreat_below && now >= f.retreat_until + 200) {
        Vec3 away = a.position - t->position;
        const float len = std::sqrt(away.x * away.x + away.z * away.z);
        if (len > 1) {
            Vec3 goal = a.position + Vec3{away.x / len * 500.0f, 0, away.z / len * 500.0f};
            Vec3 g;
            if (s_->room_ && s_->room_->mesh.ground(goal, g)) goal = g;
            a.running = true;
            if (s_->walk_to(a, goal)) {
                f.retreat_until = now + 40;
                f.turn = 0;
                return;
            }
        }
    }

    // Fernkampf, wenn eine Fernwaffe da ist und das Ziel weiter weg steht.
    // Gefährten feuern höchstens f.auto_shots Schüsse (F5 bis F8, Handbuch S. 7), danach kämpfen sie im Nahkampf.
    const bool may_shoot = f.auto_shots != 0 || side(a.handle) != Side::Hero;
    if (can_shoot(a.handle) && d > 350 && d < kRangedReach && may_shoot) {
        f.turn = 0;  // 0x482100: who shoots leaves the line
        if (now >= f.cooldown_until) {
            a.path.clear();
            a.path_index = 0;
            if (start_ranged(f, a, tgt)) {
                f.cooldown_until = now + f.phase_frames + p.delay * 2;
                if (f.auto_shots > 0 && side(a.handle) == Side::Hero) --f.auto_shots;
            }
        }
        return;
    }

    if (circles(f, a, *t)) return;
    const float reach = melee_reach(a.handle) + radius_of(fighter(tgt));
    if (in_reach(a, *t)) {
        join_round(f);
        if (!a.path.empty()) {
            a.path.clear();
            a.path_index = 0;
        }
        a.yaw = yaw_to(a.position, t->position, a.yaw);
        if (f.phase == Phase::Shield) return;
        if (now < f.cooldown_until || waits_for_turn(f, a, tgt)) return;
        // Angriff wählen (eigene Regel): meist der schnelle Hieb, dazu Ausfall, Schwünge, Hieb nach hinten.
        const double r = roll();
        int32_t code = attack_code::kQuick;
        if (r >= 0.5 && r < 0.65)
            code = attack_code::kLunge;
        else if (r >= 0.65 && r < 0.8)
            code = attack_code::kSwipeRight;
        else if (r >= 0.8)
            code = attack_code::kSwipeLeft;
        if (start_attack(f, a, code, tgt, true, t->position)) f.cooldown_until = now + f.phase_frames + p.delay;
        return;
    }
    approach(f, a, *t, reach * 0.8f);
}

}  // namespace silver::game
