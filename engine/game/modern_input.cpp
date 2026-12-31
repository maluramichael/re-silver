// Erstes modernes Schema mit WASD und Aktionstasten (docs/xp-build.md Meilenstein 9, docs/module-kampf.md).
// Erzeugt nur Commands.
#include "game/modern_input.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/angles.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "world/navigation.h"

namespace silver::game {

namespace {

constexpr float kFarthestLook = 20000;  // room units along the ray, for a pointer on the horizon or above it

// Where the ray through a background pixel meets the height of the hero. Most of a picture is wall and backdrop
// without a floor (gno/boilarea: 7 of 8 pixels), the hero looks there all the same.
Vec3 level_point(const GameSession& s, int bg_x, int bg_y, float height) {
    Vec3 origin, direction;
    camera_ray(s.room().projection, float(bg_x) + 0.5f, float(bg_y) + 0.5f, origin, direction);
    const float drop = origin.y - height;
    const bool meets = drop > 0 && -direction.y * kFarthestLook > drop;
    Vec3 p = origin + direction * (meets ? drop / -direction.y : kFarthestLook);
    p.y = height;
    return p;
}

}  // namespace

int32_t ModernInput::pick_target(const GameSession& s, Pick pick) const {
    const bool cycle = pick == Pick::Next;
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
    const Actor* hero = s.primary_actor();
    if (!hero) return;
    update_target(in, s, *hero);
    face_pointer(in, s, *hero, out);
    walk(in, s, *hero, out);
    press_actions(in, out);
}

void ModernInput::update_target(const InputFrame& in, const GameSession& s, const Actor& hero) {
    // Ziel halten, solange es lebt und nah genug ist, sonst neu im Blickkegel wählen.
    const Actor* t = target_ ? s.actor(target_) : nullptr;
    if (!t || t->dead || t->gone || dist_xz(t->position, hero.position) > kTargetRange * 2) target_ = 0;
    if (in.ui.key('T')) target_ = pick_target(s, Pick::Next);
    if (!target_) target_ = pick_target(s, Pick::Nearest);
    if (target_) {
        hover_.kind = Hover::Kind::Enemy;
        hover_.actor = target_;
    }
}

void ModernInput::face_pointer(const InputFrame& in, const GameSession& s, const Actor& hero,
                               std::vector<Command>& out) const {
    int x = 0, y = 0;
    output_to_background(s, in, in.ui.mouse_x, in.ui.mouse_y, x, y);
    Vec3 point;
    if (!floor_point_at(s, x, y, point)) point = level_point(s, x, y, hero.position.y);
    out.push_back(Command::face(point));
}

void ModernInput::walk(const InputFrame& in, const GameSession& s, const Actor& hero, std::vector<Command>& out) const {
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
            const float d = dist_xz(hero.position, e.walk_to);
            const float dot = (e.walk_to.x - hero.position.x) * mx + (e.walk_to.z - hero.position.z) * mz;
            if (d < kExitTouch && dot > 0) {
                out.push_back(Command::use_exit(e.exit, in.shift));
                break;
            }
        }
    }
}

void ModernInput::press_actions(const InputFrame& in, std::vector<Command>& out) const {
    const ui::UiInput& u = in.ui;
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
