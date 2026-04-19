#include "track_PNL.hpp"

PNLTracker::PNLTracker(PositionTracker& pos)
    : pos_(pos)
{}

void PNLTracker::on_fill(SIDE side, uint32_t qty, int32_t price) {
    int64_t notional = static_cast<int64_t>(qty) * price;
    if (side == SIDE::BUY) {
        total_buy_notional_  += notional;
    }
    else {
        total_sell_notional_ += notional;
    }
}

void PNLTracker::update_mark_price(int32_t mark_price) {
    mark_price_ = mark_price;
}

int64_t PNLTracker::get_realized_pnl() const {
    std::cout << total_buy_notional_ << std::endl;
    std::cout << total_sell_notional_ << std::endl;
    return total_sell_notional_ - total_buy_notional_;
}

int64_t PNLTracker::get_unrealized_pnl() const {
    // Cast through int32_t to recover signed position (stored as uint32_t, wraps for net-short)
    int64_t pos = static_cast<int64_t>(static_cast<int32_t>(pos_.getPosition().raw()));
    return pos * mark_price_;
}

int64_t PNLTracker::get_total_pnl() const {
    return get_realized_pnl() + get_unrealized_pnl();
}
