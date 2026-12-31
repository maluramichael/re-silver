#pragma once
#include <cstdint>
#include <vector>

#include "game/input.h"

namespace silver::game {

struct Actor;

// The modern scheme (engine/game/modern_input.cpp, our own layout): W, A, S, D moves relative to the room camera
// (Command::MoveDir, Shift runs), the hero always looks at the point under the mouse pointer (Command::Face).
// Left button: talk to a figure, leave through a door, anywhere else a slash or a shot. Right button held: shield.
// The attack keys aim at the same target as the left button: J slash, U swing left, O swing right, I lunge, K backhand,
// L special, Space dodge, E held shield, F ranged attack, T next target (all can be bound, game/key_bindings.h). The
// hero keys are those of the classic scheme, but not while Ctrl is held: Ctrl and a digit choose an orb
// (game/magic_input.h). The Ctrl and Shift gestures of the classic scheme and its click to walk are off.
class ModernInput : public ClassicInput {
public:
    static constexpr float kTargetCone = 70;    // degrees to each side of the direction to the pointer
    static constexpr float kTargetRange = 700;  // Raumeinheiten
    static constexpr float kExitTouch = 90;     // Hineinlaufen in den Ausgang: Abstand zur Schwelle

    void update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) override;
    int32_t target() const { return target_; }

private:
    enum class Pick { Nearest, Next };
    struct Pointer {
        int x = 0, y = 0;   // background pixel
        int32_t enemy = 0;  // the enemy under it
        Vec3 point;         // the room point there
    };
    static Pointer pointer_at(const InputFrame& in, const GameSession& s, const Actor& hero);
    // The steps of update.
    void update_target(const InputFrame& in, const GameSession& s, const Actor& hero, const Pointer& pointer);
    void left_click(const InputFrame& in, const GameSession& s, const Pointer& pointer, std::vector<Command>& out);
    void walk(const InputFrame& in, const GameSession& s, const Actor& hero, std::vector<Command>& out) const;
    void press_actions(const InputFrame& in, std::vector<Command>& out);
    int32_t pick_target(const GameSession& s, Pick pick, const Vec3& towards) const;
    int32_t target_ = 0;
    int32_t chosen_ = 0;       // the target the player picked with KeyAction::NextTarget
    bool right_held_ = false;  // the right button went down in the world and is still down
};

}  // namespace silver::game
