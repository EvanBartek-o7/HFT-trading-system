#pragma once
#ifndef RISK_SYSTEM_HPP
#define RISK_SYSTEM_HPP

#include <cstdint>
#include <chrono>
#include "types.hpp"
#include "update_position.hpp"
#include "track_exposure.hpp"
#include "track_PNL.hpp"
#include "oe_client.hpp"

// Forward declare to avoid circular include
class Strategy;

// ── Risk limits configuration ─────────────────────────────────────────────────
struct RiskLimits {
    uint32_t max_order_qty;         // (a) max qty a single order may request
    uint32_t max_qty_per_side;      // (b) max total outstanding qty on one side
    int64_t  max_exposure;          // (c) max exposure per side after this order
    int32_t  min_price;             // (d) valid price lower bound (inclusive)
    int32_t  max_price;             // (d) valid price upper bound (inclusive)
    double   max_price_bands;       // (d) fat-finger: max fraction from best bid/ask (e.g. 0.05)
    int32_t  max_position;          // (e) max |position| allowed
    uint32_t max_orders_per_second; // (f) max orders sent in any 1-second window
    uint32_t max_orders_per_seq;    // (g) max orders sent per market-data seq update
    uint32_t max_unacked_orders;    // (h) max orders in PENDING state at once
    int64_t  shutdown_min_pnl;      // (6) emergency stop if total_pnl drops below this
    int32_t  shutdown_max_position; // (6) emergency stop if |position| exceeds this
};

// ── RiskSystem ────────────────────────────────────────────────────────────────
class RiskSystem {
public:
    RiskSystem(Strategy& strat, OrderEntryClient& oe, PositionTracker& pos, ExposureTracker& exposure, RiskLimits limits, PNLTracker& pnl);
    ~RiskSystem();

    // Wire OEClient callbacks to update PositionTracker and PNLTracker on fills
    void wire_callbacks(uint32_t symbol_id);

    // Gate for new orders — returns true if the order is allowed
    bool check_order(SIDE side, uint32_t qty, int32_t price);

    // Gate for modify orders — diffs against existing order qty then re-runs checks
    bool check_modify(uint64_t order_id, SIDE side, uint32_t new_qty, int32_t new_price);

    // Call from main loop after each live market-data packet is processed
    void on_seq_update();
    void update_market(int32_t best_bid, int32_t best_ask);

    // Cancel all LIVE / PARTIALLY_FILLED orders
    void cancel_all_orders();

    // Shut down: cancel all orders then signal strategy shutdown
    void shutdown();

    // Call before sending closing/flatten orders to prevent PNL-triggered
    // emergency shutdown from disconnecting while fills are in flight.
    void enter_closing_mode();

    // Returns true if an emergency shutdown has been triggered
    bool is_shutdown() const { return shutdown_triggered_; }

    // Returns the maximum qty that would pass exposure + position checks for this side.
    // Does NOT increment any rate-limit or seq counters.
    uint32_t qty_headroom(SIDE side) const;

    // Accessors for monitoring
    ExposureTracker& get_exposure_tracker() { return exposure_; }

private:
    Strategy&         strat_;
    OrderEntryClient& oe_;
    PositionTracker&  pos_;
    RiskLimits        limits_;
    ExposureTracker   exposure_;
    PNLTracker&       pnl_;

    uint32_t symbol_id_ = 0;

    // (f) orders-per-second rate limiter
    uint32_t                               orders_this_second_ = 0;
    std::chrono::steady_clock::time_point  second_window_start_;

    // (g) orders per market-data seq update
    uint32_t orders_this_seq_ = 0;

    // (d) latest best bid/ask from market data
    int32_t best_bid_ = 0;
    int32_t best_ask_ = 0;

    // (6) emergency shutdown state
    bool shutdown_triggered_ = false;
    void check_shutdown_conditions();
};

#endif // RISK_SYSTEM_HPP
