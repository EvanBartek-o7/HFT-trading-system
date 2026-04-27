#include "track_PNL.hpp"

PNLTracker::PNLTracker(PositionTracker& pos)
    : pos_(pos)
    , realized_pnl_(0)
    , avg_cost_(0.0)
    , mark_price_(0)
{}

void PNLTracker::on_fill(SIDE side, uint32_t qty, int32_t price) {
    int32_t current_pos = static_cast<int32_t>(pos_.getPosition().raw());

    int32_t fill_qty_signed = (side == SIDE::BUY)
                            ?  static_cast<int32_t>(qty)
                            : -static_cast<int32_t>(qty);
    int32_t prev_pos = current_pos - fill_qty_signed;

    if (side == SIDE::BUY) {
        int32_t covered = 0;
        if (prev_pos < 0) {
            // Covering short inventory — realized
            covered = std::min(static_cast<int32_t>(qty), -prev_pos);
            realized_pnl_ += static_cast<int64_t>(covered) * static_cast<int64_t>(avg_cost_ - price);
        }

        // Remaining qty builds a new long position
        int32_t new_long_qty = static_cast<int32_t>(qty) - covered;
        if (new_long_qty > 0 && current_pos > 0) {
            int32_t prior_long = std::max(prev_pos, 0);  // 0 if we were short
            avg_cost_ = (avg_cost_ * prior_long + static_cast<double>(price) * new_long_qty)
                      / current_pos;
        } else if (current_pos == 0) {
            avg_cost_ = 0.0;  // flat — reset basis
        }

    } else {
        int32_t covered = 0;
        if (prev_pos > 0) {
            // Selling long inventory — realized
            covered = std::min(static_cast<int32_t>(qty), prev_pos);
            realized_pnl_ += static_cast<int64_t>(covered) * static_cast<int64_t>(price - avg_cost_);
        }

        // Remaining qty builds a new short position
        int32_t new_short_qty = static_cast<int32_t>(qty) - covered;
        if (new_short_qty > 0 && current_pos < 0) {
            int32_t prior_short = -std::min(prev_pos, 0);  // 0 if we were long
            avg_cost_ = (avg_cost_ * prior_short + static_cast<double>(price) * new_short_qty)
                      / (-current_pos);
        } else if (current_pos == 0) {
            avg_cost_ = 0.0;  // flat — reset basis
        }
    }
}

void PNLTracker::update_mark_price(int32_t mark_price) {
    mark_price_ = mark_price;
}

int64_t PNLTracker::get_realized_pnl() const {
    return realized_pnl_;
}

int64_t PNLTracker::get_unrealized_pnl() const {
    int64_t pos = static_cast<int64_t>(static_cast<int32_t>(pos_.getPosition().raw()));
    double  upnl = static_cast<double>(pos) * (static_cast<double>(mark_price_) - avg_cost_);
    return static_cast<int64_t>(upnl);
}

int64_t PNLTracker::get_total_pnl() const {
    return get_realized_pnl() + get_unrealized_pnl();
}