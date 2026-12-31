#pragma once
#include <cstdint>
#include <vector>

#include "game/input.h"

namespace silver::game {

// Modernes Schema (Meilenstein 9, erste Fassung; engine/game/modern_input.cpp): WASD bewegt relativ zur Raumkamera
// (Command::MoveDir, Umschalt rennt), Aktionstasten statt Mausgesten mit automatischem Ziel im Blickkegel. Maus und
// Tasten des klassischen Schemas (Klick gehen, Ausgänge, 1 bis 3, Tab) bleiben nutzbar.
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
    int32_t pick_target(const GameSession& s, bool cycle);
    int32_t target_ = 0;
};

}  // namespace silver::game
