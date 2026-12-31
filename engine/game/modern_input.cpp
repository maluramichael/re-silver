// The modern scheme: W, A, S, D, the mouse buttons and action keys (docs/kampf/steuerung.md). Produces only Commands.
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

float yaw_towards(const Actor& from, const Vec3& to) {
    return std::atan2(to.x - from.position.x, to.z - from.position.z) * 180.0f / kPi;
}

}  // namespace

int32_t ModernInput::pick_target(const GameSession& s, Pick pick, const Vec3& towards) const {
    const bool cycle = pick == Pick::Next;
    const Actor* hero = s.primary_actor();
    const CombatSystem* cs = s.combat();
    if (!hero || !cs) return 0;
    // By distance, in the cone around the pointer. The change of target looks all around and takes the one after
    // the current.
    const float aim = yaw_towards(*hero, towards);
    std::vector<std::pair<float, int32_t>> list;
    for (const auto& kv : s.actors()) {
        const Actor& a = kv.second;
        if (a.dead || a.gone || !cs->hostile(hero->handle, a.handle)) continue;
        const float d = dist_xz(hero->position, a.position);
        if (d > kTargetRange * (cycle ? 2.0f : 1.0f)) continue;
        if (!cycle && std::fabs(wrap180(yaw_towards(*hero, a.position) - aim)) > kTargetCone) continue;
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
    hover_ = Hover();
    if (!in.ctrl) select_heroes(in, out);  // Ctrl and a digit choose an orb (game/magic_input.cpp)
    if (!s.has_room()) return;
    update_shots(in, out);
    update_hover(in, s);
    const Actor* hero = s.primary_actor();
    if (!hero) return;
    const Pointer pointer = pointer_at(in, s, *hero);
    update_target(in, s, *hero, pointer);
    out.push_back(Command::face(pointer.point));
    walk(in, s, *hero, out);
    if (in.ui.left_pressed) left_click(in, s, pointer, out);
    press_actions(in, out);
}

ModernInput::Pointer ModernInput::pointer_at(const InputFrame& in, const GameSession& s, const Actor& hero) {
    Pointer p;
    output_to_background(s, in, in.ui.mouse_x, in.ui.mouse_y, p.x, p.y);
    if (!floor_point_at(s, p.x, p.y, p.point)) p.point = level_point(s, p.x, p.y, hero.position.y);
    const int32_t under = actor_at(s, p.x, p.y, kTargetMargin);
    const CombatSystem* cs = s.combat();
    if (under && cs && cs->hostile(hero.handle, under)) p.enemy = under;
    return p;
}

void ModernInput::update_target(const InputFrame& in, const GameSession& s, const Actor& hero, const Pointer& pointer) {
    // The target chosen with KeyAction::NextTarget stays until it falls, is too far away or the player clicks on
    // another enemy.
    const Actor* t = chosen_ ? s.actor(chosen_) : nullptr;
    if (!t || t->dead || t->gone || dist_xz(t->position, hero.position) > kTargetRange * 2) chosen_ = 0;
    if (pointer.enemy && in.ui.left_pressed) chosen_ = 0;
    if (in.ui.key(keys()[KeyAction::NextTarget])) chosen_ = pick_target(s, Pick::Next, pointer.point);
    target_ = chosen_ ? chosen_ : pointer.enemy;
    if (!target_) target_ = pick_target(s, Pick::Nearest, pointer.point);
    // The pointer shows what a left click does. A figure to talk to and an open door keep it, a shut door does not:
    // doors are shut as long as enemies are about, and there the player fights.
    if (!target_ || hover_.kind == Hover::Kind::Talk || hover_.kind == Hover::Kind::Exit) return;
    hover_.kind = Hover::Kind::Enemy;
    hover_.actor = pointer.enemy ? pointer.enemy : target_;
}

void ModernInput::left_click(const InputFrame& in, const GameSession& s, const Pointer& pointer,
                             std::vector<Command>& out) {
    if (hover_.kind == Hover::Kind::Enemy || hover_.kind == Hover::Kind::Floor || hover_.kind == Hover::Kind::None)
        out.push_back(aimed(s, Command::act(quick_attack(s), target_), pointer.x, pointer.y));
    else
        click_world(in, s, FloorHit(), out);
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

void ModernInput::press_actions(const InputFrame& in, std::vector<Command>& out) {
    const ui::UiInput& u = in.ui;
    auto act = [&](Command::Action a) { out.push_back(Command::act(a, target_)); };
    if (u.key(keys()[KeyAction::Slash])) act(Command::Action::Slash);
    if (u.key(keys()[KeyAction::SwipeLeft])) act(Command::Action::SwipeLeft);
    if (u.key(keys()[KeyAction::SwipeRight])) act(Command::Action::SwipeRight);
    if (u.key(keys()[KeyAction::Lunge])) act(Command::Action::Lunge);
    if (u.key(keys()[KeyAction::Backslash])) act(Command::Action::Backslash);
    if (u.key(keys()[KeyAction::Special])) act(Command::Action::Special);
    if (u.key(keys()[KeyAction::Ranged])) act(Command::Action::Ranged);
    if (u.key(keys()[KeyAction::Dodge])) act(Command::Action::Dodge);
    // Only a press that reached the world raises the shield, not one that closed a menu or went to a portrait.
    right_held_ = u.right_down && (right_held_ || u.right_pressed);
    if (right_held_ || in.key_down[keys()[KeyAction::Shield]]) act(Command::Action::Shield);
}

}  // namespace silver::game
