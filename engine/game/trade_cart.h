#pragma once
#include <cstddef>
#include <vector>

#include "game/items_system.h"

namespace silver::game {

class GameSession;

// The cart of the trade window (manual page 16): goods are only bought when the player confirms.
class TradeCart {
public:
    void open(TradeRequest request);
    bool is_open() const { return request_.valid(); }
    const TradeRequest& request() const { return request_; }
    const std::vector<int>& items() const { return items_; }  // item types in the order they were put in

    int spent(const ItemSystem& items) const;
    // false: no such offer, no price, or the gold of the party does not cover it on top of the cart.
    bool add(size_t offer, const ItemSystem& items);
    bool take_back();  // manual page 16: the right button takes a purchase back
    // Buys the cart for the controlled hero, closes and returns how many goods were bought.
    int buy(GameSession& g, ItemSystem& items);
    void cancel();

private:
    TradeRequest request_;
    std::vector<int> items_;
};

}  // namespace silver::game
