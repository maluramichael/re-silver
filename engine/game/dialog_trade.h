#pragma once
#include <cstdint>
#include <optional>

namespace silver::game {

class GameSession;
class ItemSystem;
class TradeCart;

// Ties a '$' answer of a dialogue (DialogPhase::Trade) to the cart of the trade window. The dialogue waits in that
// phase until someone sends DialogClose, so the window and the dialogue have to be kept in step.
class DialogTrade {
public:
    // Call once per frame, before the window takes its input. Opens the cart for a new merchant answer and cancels it
    // when the dialogue went on without it (the autopilot closes merchants itself). true: submit DialogClose now,
    // because the window was closed or nobody has goods. Said once per answer, commands only run with the next tick.
    bool update(const GameSession& g, const ItemSystem& items, TradeCart& cart);

private:
    std::optional<uint32_t> step_;  // DialogRunner::serial of the answer the cart was opened for
    bool left_ = false;
};

}  // namespace silver::game
