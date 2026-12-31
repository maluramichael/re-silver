#pragma once
// Session states of older versions for the tests: a new one with the fields taken out that came later.
#include <algorithm>
#include <cstdint>
#include <vector>

#include "game/game_session.h"
#include "game/state_bytes.h"

namespace silver::test {

// Version 26 added Actor::face_point and face_active, 13 bytes per figure. They are found by their neighbours. False
// when a figure of the session is not in the state.
inline bool drop_face_points(std::vector<uint8_t>& state, const game::GameSession& s) {
    constexpr std::ptrdiff_t kMoveDir = 13, kFacePoint = 13;
    auto from = state.begin();
    for (const auto& entry : s.actors()) {
        const game::Actor& a = entry.second;
        game::StateWriter w;
        w.vec(a.move_dir), w.b(a.move_dir_active);
        w.vec(a.face_point), w.b(a.face_active);
        w.i32(a.hp), w.i32(a.hp_max), w.i32(a.mp), w.i32(a.mp_max);
        w.f32(a.time_scale);
        const std::vector<uint8_t> fields = w.bytes();
        const auto at = std::search(from, state.end(), fields.begin(), fields.end());
        if (at == state.end()) return false;
        from = state.erase(at + kMoveDir, at + kMoveDir + kFacePoint);
    }
    return true;
}

}  // namespace silver::test
