// The hero faces the point of Command::Face (modern controls, docs/kampf/steuerung.md "Modern").
#include <cmath>

#include "core/angles.h"
#include "game/char_script.h"
#include "game/game_session.h"

namespace silver::game {

namespace {

// Loop of the original for walking backwards, made for the skeleton all heroes share. No movement table names it,
// only room scripts play it (palace/s_throne, rain/temple and others).
constexpr const char* kBackwardWalk = "stepb";
constexpr float kTurnBack = 90;  // degrees between the way and the facing
constexpr float kKeepBack = 80;  // less to change back, otherwise the legs flicker on the way to the side

}  // namespace

// Who turns the hero himself goes first: a scene, a command list, a way the player did not click, a blow, a hit, a
// spell. The raised shield (hold) turns with him.
bool GameSession::faces_point(const Actor& a) const {
    if (!a.face_active || input_system_ != 1) return false;
    if (charscripts_->pc_of(a.handle) >= 0 && !charscripts_->halted(a.handle)) return false;
    if (a.move_dir_active) return true;  // walking ends every other animation
    if (a.one_shot && !a.hold) return false;
    return a.path.empty() || a.ordered;
}

const AnimInfo* GameSession::backward_walk(const Actor& a, const Vec3& way) {
    const AnimInfo* back = char_anim(a, kBackwardWalk);
    if (!back || back->root_motion <= 0) return nullptr;
    const float turn = std::fabs(wrap180(yaw_to(Vec3(), way, a.yaw) - a.yaw));
    return turn > (a.anim == back->path ? kKeepBack : kTurnBack) ? back : nullptr;
}

}  // namespace silver::game
