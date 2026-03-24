#pragma once
#ifndef TRACK_PNL_HPP
#define TRACK_PNL_HPP

#include <cstdint>
#include "update_position.hpp"

class PNLTracker {
public:
    explicit PNLTracker(PositionTracker& pos);

    // Call on every fill received from the exchange
    void on_fill(SIDE side, uint32_t qty, int32_t price);

    // Call after each market data update with latest mid/last-trade price
    void update_mark_price(int32_t mark_price);

    // realized PNL = total_sell_notional - total_buy_notional
    int64_t get_realized_pnl()   const;

    // unrealized PNL = position * mark_price  (mark-to-market)
    int64_t get_unrealized_pnl() const;

    int64_t get_total_pnl()      const;

private:
    PositionTracker& pos_;
    int64_t total_buy_notional_  = 0;  // sum of price*qty for all buy fills
    int64_t total_sell_notional_ = 0;  // sum of price*qty for all sell fills
    int32_t mark_price_          = 0;
};

#endif // TRACK_PNL_HPP
