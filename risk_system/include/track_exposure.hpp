#pragma once
#ifndef TRACK_EXPOSURE_HPP
#define TRACK_EXPOSURE_HPP

#include <cstdint>
#include <utility>
#include "update_position.hpp"
#include "../../orderEntry/include/oe_client.hpp"

class ExposureTracker {
public:
    ExposureTracker(OrderEntryClient& oe, PositionTracker& pos, uint32_t symbol_id);

    // buy_exposure  = position + total outstanding buy qty
    // sell_exposure = -position + total outstanding sell qty
    int64_t  get_net_exposure()        const;
    int64_t  get_buy_exposure()         const;
    int64_t  get_sell_exposure()        const;

    uint32_t get_outstanding_buy_qty()  const;
    uint32_t get_outstanding_sell_qty() const;

private:
    OrderEntryClient& oe_;
    PositionTracker&  pos_;

    uint32_t symbol_id_;

    // Returns {outstanding_buy_qty, outstanding_sell_qty} for PENDING/LIVE/PARTIALLY_FILLED orders
    std::pair<uint32_t, uint32_t> sum_outstanding() const;
};

#endif // TRACK_EXPOSURE_HPP
