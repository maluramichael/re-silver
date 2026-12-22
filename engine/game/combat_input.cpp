// Kampfeingabe: Strg-Gesten des klassischen Schemas (Handbuch S. 6 und 7) und das erste moderne Schema mit WASD und
// Aktionstasten (docs/xp-build.md Meilenstein 9, docs/module-kampf.md). Beide erzeugen nur Commands.
#include <algorithm>
#include <cmath>
#include <limits>

#include "game/combat.h"
#include "game/game_session.h"
#include "game/input.h"
#include "world/navigation.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;

float wrap180(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

}  // namespace

bool shots_key(const ui::UiInput& u, const KeyBindings& keys, int& shots) {
    constexpr int kShots[] = {1, 3, 5, -1};
    for (int k = 0; k < 4; ++k)
        if (u.key(keys.vk[size_t(KeyAction::Shots1) + size_t(k)])) {
            shots = kShots[k];
            return true;
        }
    return false;
}

int32_t actor_at(const GameSession& s, int bg_x, int bg_y, int margin) {
    if (!s.has_room()) return 0;
    const CameraProjection& proj = s.room().projection;
    int32_t best = 0;
    float best_depth = std::numeric_limits<float>::max();
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        if (a.dead || a.gone || a.hero || !a.set || a.set->model.empty()) continue;
        const float h = a.set->info && a.set->info->height > 0 ? a.set->info->height : 230.0f;
        float fx = 0, fy = 0, fd = 0, hx = 0, hy = 0, hd = 0;
        if (!proj.project(a.position, fx, fy, fd) || !proj.project(a.position + Vec3{0, h, 0}, hx, hy, hd)) continue;
        const float top = std::min(fy, hy), bottom = std::max(fy, hy);
        const float half = std::max(8.0f, (bottom - top) * 0.3f);
        const float cx = (fx + hx) * 0.5f;
        if (bg_x < cx - half - margin || bg_x > cx + half + margin) continue;
        if (bg_y < top - margin || bg_y > bottom + margin) continue;
        if (fd < best_depth) best_depth = fd, best = a.handle;
    }
    return best;
}

void camera_ground_axes(const GameSession& s, Vec3& right, Vec3& forward) {
    right = {1, 0, 0};
    forward = {0, 0, 1};
    if (!s.has_room()) return;
    const CameraProjection& p = s.room().projection;
    // Bildschirm rechts = Kameraachse right, Bildschirm oben = in die Tiefe = forward, beide in die Bodenebene gelegt.
    float rl = std::sqrt(p.right.x * p.right.x + p.right.z * p.right.z);
    float fl = std::sqrt(p.forward.x * p.forward.x + p.forward.z * p.forward.z);
    if (rl > 0.001f) right = {p.right.x / rl, 0, p.right.z / rl};
    if (fl > 0.001f)
        forward = {p.forward.x / fl, 0, p.forward.z / fl};
    else
        forward = {-right.z, 0, right.x};  // Blick senkrecht nach unten: Tiefe quer zu rechts
}

// ---------------------------------------------------------------------------------------------------------
// Klassisch

bool ClassicInput::update_combat(const InputFrame& in, const GameSession& s, std::vector<Command>& out) {
    const ui::UiInput& u = in.ui;
    const bool combat_key = in.ctrl || in.shift;
    const Actor* hero = s.primary_actor();
    const CombatSystem* cs = s.combat();
    // F5 bis F8: Schüsse eines Gefährten beim automatischen Feuern, 1, 3, 5, unbegrenzt (Handbuch S. 7).
    int shots = 0;
    if (shots_key(u, keys(), shots)) out.push_back(Command::set_shots(shots));
    int bx = 0, by = 0;
    output_to_background(s, in, u.mouse_x, u.mouse_y, bx, by);

    // Figur unter der Maus: mit Strg oder Umschalt zeigt der Zeiger das Schwert (Handbuch S. 7).
    int32_t under = 0;
    if (combat_key) {
        under = actor_at(s, bx, by, in.shift ? kTargetMarginShift : kTargetMargin);
        if (under) {
            hover_.kind = Hover::Kind::Enemy;
            hover_.actor = under;
        }
    }
    auto floor_point = [&](Vec3& p) {
        Vec3 o, d;
        camera_ray(s.room().projection, float(bx) + 0.5f, float(by) + 0.5f, o, d);
        if (strike_zone(s.room().zones, o, o + d * 1e5f, &p)) return true;  // Schuss auf eine Zielfläche
        FloorHit hit = s.room().mesh.raycast(o, d);
        if (hit.hit) p = hit.point;
        return hit.hit;
    };
    auto emit = [&](Command::Action a, int32_t target) {
        Command c = Command::act(a, target);
        if (!target) c.has_point = floor_point(c.target);
        out.push_back(c);
    };
    const bool ranged = cs && hero && cs->fighter(hero->handle) && cs->fighter(hero->handle)->ranged >= 0;

    // Linke Taste
    if (u.left_pressed && combat_key) {
        l_active_ = true;
        l_done_ = false;
        l_x_ = u.mouse_x;
        l_y_ = u.mouse_y;
        l_time_ = u.time;
        l_target_ = under;
    }
    if (l_active_) {
        const int dx = u.mouse_x - l_x_, dy = u.mouse_y - l_y_;
        if (!l_done_ && (std::abs(dx) >= kSwipePixels || std::abs(dy) >= kSwipePixels)) {
            // Handbuch S. 6, 7: Maus nach links/rechts Schwung, nach vorn (Bildschirm oben) Ausfall, nach hinten
            // Rückhand.
            Command::Action a;
            if (std::abs(dx) >= std::abs(dy))
                a = dx < 0 ? Command::Action::SwipeLeft : Command::Action::SwipeRight;
            else
                a = dy < 0 ? Command::Action::Lunge : Command::Action::Backslash;
            emit(a, l_target_);
            l_done_ = true;
        }
        if (!l_done_ && u.left_down && u.time - l_time_ >= kSpecialSeconds) {
            emit(Command::Action::Special, l_target_);
            l_done_ = true;
        }
        if (!u.left_down || u.left_released) {
            if (!l_done_) emit(ranged ? Command::Action::Ranged : Command::Action::Slash, l_target_);
            l_active_ = false;
        }
    }

    // Rechte Taste: kurz Ausweichen, gehalten Schild (der Schildbefehl kommt je Takt, solange gehalten).
    if (u.right_pressed && in.ctrl) {
        r_active_ = true;
        r_shield_ = false;
        r_time_ = u.time;
    }
    if (r_active_) {
        if (u.right_down && !u.right_released && u.time - r_time_ >= kTapSeconds) r_shield_ = true;
        if (r_shield_ && u.right_down) emit(Command::Action::Shield, 0);
        if (!u.right_down || u.right_released) {
            if (!r_shield_) emit(Command::Action::Dodge, 0);
            r_active_ = false;
        }
    }
    return combat_key || l_active_;
}

// ---------------------------------------------------------------------------------------------------------
// Modern

int32_t ModernInput::pick_target(const GameSession& s, bool cycle) {
    const Actor* hero = s.primary_actor();
    const CombatSystem* cs = s.combat();
    if (!hero || !cs) return 0;
    // Kandidaten im Blickkegel nach Abstand; Wechsel (T) nimmt den nächsten nach dem bisherigen.
    std::vector<std::pair<float, int32_t>> list;
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        if (a.dead || a.gone || !cs->hostile(hero->handle, a.handle)) continue;
        const float d = dist_xz(hero->position, a.position);
        if (d > kTargetRange * (cycle ? 2.0f : 1.0f)) continue;
        const float yaw = std::atan2(a.position.x - hero->position.x, a.position.z - hero->position.z) * 180.0f / kPi;
        if (!cycle && std::fabs(wrap180(yaw - hero->yaw)) > kTargetCone) continue;
        list.push_back({d, a.handle});
    }
    std::sort(list.begin(), list.end());
    if (list.empty()) return 0;
    if (!cycle) return list.front().second;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].second == target_) return list[(i + 1) % list.size()].second;
    return list.front().second;
}

void ModernInput::update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) {
    ClassicInput::update(in, s, out);
    if (!s.has_room()) return;
    const ui::UiInput& u = in.ui;
    const Actor* hero = s.primary_actor();
    if (!hero) return;

    // Ziel halten, solange es lebt und nah genug ist, sonst neu im Blickkegel wählen.
    const Actor* t = target_ ? s.actor(target_) : nullptr;
    if (!t || t->dead || t->gone || dist_xz(t->position, hero->position) > kTargetRange * 2) target_ = 0;
    if (u.key('T')) target_ = pick_target(s, true);
    if (!target_) target_ = pick_target(s, false);
    if (target_) {
        hover_.kind = Hover::Kind::Enemy;
        hover_.actor = target_;
    }

    // WASD relativ zur Kamera (Bildschirm oben = in die Tiefe), Umschalt rennt.
    Vec3 right, forward;
    camera_ground_axes(s, right, forward);
    float mx = 0, mz = 0;
    if (in.key_down[keys()[KeyAction::Forward]]) mx += forward.x, mz += forward.z;
    if (in.key_down[keys()[KeyAction::Back]]) mx -= forward.x, mz -= forward.z;
    if (in.key_down[keys()[KeyAction::Right]]) mx += right.x, mz += right.z;
    if (in.key_down[keys()[KeyAction::Left]]) mx -= right.x, mz -= right.z;
    const float len = std::sqrt(mx * mx + mz * mz);
    if (len > 0.001f) {
        out.push_back(Command::move_dir({mx / len, 0, mz / len}, in.shift));
        // Hineinlaufen in einen Ausgang (Meilenstein 9): nahe an der Schwelle und in ihre Richtung unterwegs.
        for (const RoomExit& e : s.room().exits) {
            if (s.exit_blocked(e.exit)) continue;
            const float d = dist_xz(hero->position, e.walk_to);
            const float dot = (e.walk_to.x - hero->position.x) * mx + (e.walk_to.z - hero->position.z) * mz;
            if (d < kExitTouch && dot > 0) {
                out.push_back(Command::use_exit(e.exit, in.shift));
                break;
            }
        }
    }

    // Aktionstasten mit automatischem Ziel.
    auto act = [&](Command::Action a) { out.push_back(Command::act(a, target_)); };
    if (u.key(keys()[KeyAction::Slash])) act(Command::Action::Slash);
    if (u.key(keys()[KeyAction::SwipeLeft])) act(Command::Action::SwipeLeft);
    if (u.key(keys()[KeyAction::SwipeRight])) act(Command::Action::SwipeRight);
    if (u.key(keys()[KeyAction::Lunge])) act(Command::Action::Lunge);
    if (u.key(keys()[KeyAction::Backslash])) act(Command::Action::Backslash);
    if (u.key(keys()[KeyAction::Special])) act(Command::Action::Special);
    if (u.key(keys()[KeyAction::Ranged])) act(Command::Action::Ranged);
    if (u.key(keys()[KeyAction::Dodge])) act(Command::Action::Dodge);
    if (in.key_down[keys()[KeyAction::Shield]]) act(Command::Action::Shield);
}

}  // namespace silver::game
