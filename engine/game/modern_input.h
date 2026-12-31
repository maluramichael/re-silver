#pragma once
#include <cstdint>
#include <vector>

#include "game/input.h"

namespace silver::game {

struct Actor;

// Modernes Schema (Meilenstein 9, erste Fassung; engine/game/modern_input.cpp): WASD bewegt relativ zur Raumkamera
// (Command::MoveDir, Umschalt rennt), Aktionstasten statt Mausgesten mit automatischem Ziel im Blickkegel. Maus und
// Tasten des klassischen Schemas (Klick gehen, Ausgänge, 1 bis 3, Tab) bleiben nutzbar. Der Held schaut immer zum
// Punkt unter dem Mauszeiger (Command::Face).
// Belegung (eigene Wahl): J Schlag, U Schwung links, O Schwung rechts, I Ausfall, K Rückhand, L Spezial,
// Leertaste Ausweichen, E gehalten Schild, F Fernkampf, T nächstes Ziel.
class ModernInput : public ClassicInput {
public:
    static constexpr float kTargetCone = 70;    // Grad je Seite
    static constexpr float kTargetRange = 700;  // Raumeinheiten
    static constexpr float kExitTouch = 90;     // Hineinlaufen in den Ausgang: Abstand zur Schwelle

    void update(const InputFrame& in, const GameSession& s, std::vector<Command>& out) override;
    int32_t target() const { return target_; }

private:
    enum class Pick { Nearest, Next };
    // Die Schritte von update nach dem klassischen Schema.
    void update_target(const InputFrame& in, const GameSession& s, const Actor& hero);
    void face_pointer(const InputFrame& in, const GameSession& s, const Actor& hero, std::vector<Command>& out) const;
    void walk(const InputFrame& in, const GameSession& s, const Actor& hero, std::vector<Command>& out) const;
    void press_actions(const InputFrame& in, std::vector<Command>& out) const;
    int32_t pick_target(const GameSession& s, Pick pick) const;
    int32_t target_ = 0;
};

}  // namespace silver::game
