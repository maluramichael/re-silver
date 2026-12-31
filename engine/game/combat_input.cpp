// Kampfeingabe: Strg-Gesten des klassischen Schemas (Handbuch S. 6 und 7, docs/module-kampf.md). Erzeugt nur Commands.
#include <algorithm>
#include <cmath>
#include <limits>

#include "core/angles.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/input.h"
#include "world/navigation.h"

namespace silver::game {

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
    // Bildschirm rechts = gegen die Kameraachse right (project spiegelt), oben = in die Tiefe = forward, beide in die
    // Bodenebene gelegt.
    float rl = std::sqrt(p.right.x * p.right.x + p.right.z * p.right.z);
    float fl = std::sqrt(p.forward.x * p.forward.x + p.forward.z * p.forward.z);
    if (rl > 0.001f) right = {-p.right.x / rl, 0, -p.right.z / rl};
    if (fl > 0.001f)
        forward = {p.forward.x / fl, 0, p.forward.z / fl};
    else
        forward = {-right.z, 0, right.x};  // Blick senkrecht nach unten: Tiefe quer zu rechts
}

bool floor_point_at(const GameSession& s, int bg_x, int bg_y, Vec3& p) {
    if (!s.has_room()) return false;
    Vec3 o, d;
    camera_ray(s.room().projection, float(bg_x) + 0.5f, float(bg_y) + 0.5f, o, d);
    if (strike_zone(s.room().zones, o, o + d * 1e5f, &p)) return true;  // Schuss auf eine Zielfläche
    const FloorHit hit = s.room().mesh.raycast(o, d);
    if (hit.hit) p = hit.point;
    return hit.hit;
}

Command::Action quick_attack(const GameSession& s) {
    const Actor* hero = s.primary_actor();
    const CombatSystem* cs = s.combat();
    return cs && hero && cs->can_shoot(hero->handle) ? Command::Action::Ranged : Command::Action::Slash;
}

Command act_at(const GameSession& s, Command::Action action, int32_t target, int bg_x, int bg_y) {
    Command c = Command::act(action, target);
    if (!target) c.has_point = floor_point_at(s, bg_x, bg_y, c.target);
    return c;
}

// ---------------------------------------------------------------------------------------------------------
// Klassisch

void ClassicInput::update_shots(const InputFrame& in, std::vector<Command>& out) {
    // F5 bis F8: Schüsse eines Gefährten beim automatischen Feuern, 1, 3, 5, unbegrenzt (Handbuch S. 7).
    int shots = 0;
    if (shots_key(in.ui, keys(), shots)) out.push_back(Command::set_shots(shots));
}

bool ClassicInput::update_combat(const InputFrame& in, const GameSession& s, std::vector<Command>& out) {
    const ui::UiInput& u = in.ui;
    const bool combat_key = in.ctrl || in.shift;
    update_shots(in, out);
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
    auto emit = [&](Command::Action a, int32_t target) { out.push_back(act_at(s, a, target, bx, by)); };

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
            if (!l_done_) emit(quick_attack(s), l_target_);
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

}  // namespace silver::game
