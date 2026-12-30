#include "game/trade_cart.h"

#include <string>
#include <utility>

#include "game/game_session.h"

namespace silver::game {

void TradeCart::open(TradeRequest request) {
    request_ = std::move(request);
    items_.clear();
}

int TradeCart::spent(const ItemSystem& items) const {
    int sum = 0;
    for (const int type : items_) sum += items.price(type);
    return sum;
}

bool TradeCart::add(size_t offer, const ItemSystem& items) {
    if (offer >= request_.offers.size()) return false;
    const TradeOffer& o = request_.offers[offer];
    if (o.price <= 0 || spent(items) + o.price > items.state().gold) return false;
    items_.push_back(o.item);
    return true;
}

bool TradeCart::take_back() {
    if (items_.empty()) return false;
    items_.pop_back();
    return true;
}

int TradeCart::buy(GameSession& g, ItemSystem& items) {
    const Actor* p = g.primary_actor();
    const std::string hero = p ? ItemSystem::hero_key(*p) : std::string("david");
    int bought = 0;
    for (const int type : items_) bought += items.buy(g, request_.trader, type, hero) ? 1 : 0;
    cancel();
    return bought;
}

void TradeCart::cancel() {
    request_ = TradeRequest();
    items_.clear();
}

}  // namespace silver::game
