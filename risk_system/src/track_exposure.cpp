#include "track_exposure.hpp"

ExposureTracker::ExposureTracker(OrderEntryClient& oe, PositionTracker& pos, uint32_t symbol_id)
    : oe_(oe), pos_(pos), symbol_id_(symbol_id)
{}

std::pair<uint32_t, uint32_t> ExposureTracker::sum_outstanding() const {
    uint32_t buy_qty  = 0;
    uint32_t sell_qty = 0;
    for (const auto& [id, order] : oe_.orders()) {
        if (order.symbol != symbol_id_) continue;  // ← add this
        if (order.state == OrderState::PENDING         ||
            order.state == OrderState::LIVE            ||
            order.state == OrderState::PARTIALLY_FILLED) {
            if (order.side == SIDE::BUY)
                buy_qty  += order.remaining_qty;
            else
                sell_qty += order.remaining_qty;
        }
    }
    return {buy_qty, sell_qty};
}

int64_t ExposureTracker::get_net_exposure() const {
    auto [buy_qty, sell_qty] = sum_outstanding();
    // Cast through int32_t to recover signed position (position_ is uint32_t but wraps for net-short)
    int64_t pos = static_cast<int64_t>(static_cast<int32_t>(pos_.getPosition().raw()));
    return pos + static_cast<int64_t>(buy_qty) - static_cast<int64_t>(sell_qty);
}

int64_t ExposureTracker::get_buy_exposure() const {
    auto [buy_qty, sell_qty] = sum_outstanding();
    // Cast through int32_t to recover signed position (position_ is uint32_t but wraps for net-short)
    int64_t pos = static_cast<int64_t>(static_cast<int32_t>(pos_.getPosition().raw()));
    return pos + static_cast<int64_t>(buy_qty);
}

int64_t ExposureTracker::get_sell_exposure() const {
    auto [buy_qty, sell_qty] = sum_outstanding();
    int64_t pos = static_cast<int64_t>(static_cast<int32_t>(pos_.getPosition().raw()));
    return pos - static_cast<int64_t>(sell_qty);
}

uint32_t ExposureTracker::get_outstanding_buy_qty() const {
    return sum_outstanding().first;
}

uint32_t ExposureTracker::get_outstanding_sell_qty() const {
    return sum_outstanding().second;
}
