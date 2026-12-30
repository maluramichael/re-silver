#include "game/dialog_trade.h"

#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/trade_cart.h"

namespace silver::game {

bool DialogTrade::update(const GameSession& g, const ItemSystem& items, TradeCart& cart) {
    const DialogRunner& d = g.dialog();
    if (d.phase() != DialogPhase::Trade) {
        if (step_) cart.cancel();
        step_.reset();
        return false;
    }
    if (step_ != d.serial()) {
        step_ = d.serial();
        left_ = false;
        // The partner is only set by a click on a figure; a script starts its dialogue without one.
        TradeRequest r = items.trade_request(g, d.partner());
        if (!r.valid()) r = items.trade_request(g, 0);
        cart.open(r);
        if (cart.is_open())
            log_line("Handel mit %s: %zu Waren, %d Gold", r.trader_id.c_str(), r.offers.size(), r.gold);
        else
            log_line("Handel: niemand in der Nähe hat Waren");
    }
    if (cart.is_open() || left_) return false;
    left_ = true;
    return true;
}

}  // namespace silver::game
