#pragma once
#ifndef STRATEGY_HPP
#define STRATEGY_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include <unordered_map>
#include "types.hpp"
#include "orderBook.hpp"
#include "update_position.hpp"
#include "oe_client.hpp"
#include "track_exposure.hpp"

// ── Strategy tuning parameters ────────────────────────────────────────────────
struct MMParams {
    // Quantity
    uint32_t base_qty;          // Base order size per side
    uint32_t max_qty;           // Max order size (scales up with depth signal)

    // Depth — how far into the book to look when sizing/pricing
    uint32_t depth_levels;      // Number of price levels to sample for depth signal
    uint32_t min_book_qty;      // Minimum total qty in book before we quote at all

    // Exposure
    int32_t  max_position;      // Hard position limit — stop quoting one side if breached
    int32_t  skew_threshold;    // Position size at which we start leaning quotes
    double   skew_factor;       // How aggressively to skew per unit of excess position
                                // e.g. 0.1 = shift quote by 10% of edge per unit over threshold

    // Slope — measures book imbalance / pressure, used to tilt mid estimate
    double   slope_factor;      // Weight applied to bid/ask depth imbalance when adjusting mid
                                // e.g. 0.5 = shift mid by 50% of imbalance signal
    double   slope_threshold;   // Minimum imbalance ratio to act on (e.g. 0.2 = 20% imbalance)

    // Spread
    uint32_t min_edge;          // Minimum half-spread in ticks (never quote tighter than this)
    uint32_t max_edge;          // Maximum half-spread in ticks
    uint32_t stale_ticks;       // Requote if our price drifts more than this from market
};

// ── Strategy ──────────────────────────────────────────────────────────────────
class Strategy {
public:
    Strategy(PositionTracker& pos, OrderEntryClient& oe, MMParams params, ExposureTracker& exposure);
    ~Strategy();

    Quantity get_total_qty_bought() { return position_.getTotalQtyBought(); }
    Quantity get_total_qty_sold()   { return position_.getTotalQtySold(); }
    Quantity get_position()         { return position_.getPosition(); }

    // Main entry point — call once per live market data packet per symbol
    // Samples depth, computes slope, adjusts mid, then requotes if needed
    void on_market_update(uint32_t symbol, const OrderBook& book);

    // Cancel resting quotes for a symbol
    void cancelQuotes(uint32_t symbol);

    void cancel_all_orders();
    void shutdown();

private:
    PositionTracker&  position_;
    OrderEntryClient& oe_;
    ExposureTracker& exposure_;
    MMParams          params_;

    struct Quotes {
        uint64_t bid_id    = 0;
        uint64_t ask_id    = 0;
        Price    bid_price{0};
        Price    ask_price{0};
    };
    std::unordered_map<uint32_t, Quotes> quotes_;

    // ── Internal pricing helpers ──────────────────────────────────────────────

    // Sample `depth_levels` levels of the book and return total qty on each side
    // Used to size orders and compute slope
    std::pair<uint32_t, uint32_t> sampleDepth(const OrderBook& book) const;

    // Compute slope signal: (bid_depth - ask_depth) / (bid_depth + ask_depth)
    // Returns value in [-1, 1]. Positive = more buying pressure, shift mid up
    double calcSlope(uint32_t bid_depth, uint32_t ask_depth) const;

    // Adjust mid price based on slope signal
    // In a low-vol market small imbalances are informative — tilt toward pressure
    Price adjustMid(Price raw_mid, double slope) const;

    // Compute order qty based on depth signal — more depth = larger size
    uint32_t calcQty(uint32_t total_depth) const;

    // Compute edge (half-spread) — widens slightly when position is skewed
    uint32_t calcEdge(int32_t position) const;

    // Skew both bid and ask prices to lean against position
    // Long position → lower both prices to encourage sells
    std::pair<Price, Price> applySkew(Price bid, Price ask, int32_t position) const;

    // Post a two-sided quote, cancelling any existing resting orders first
    void postQuote(uint32_t symbol, Price bid, Price ask, uint32_t qty);

    // Returns true if our resting quote has drifted too far from current market
    bool isStale(Price our_price, Price market_price) const;
};

#endif // STRATEGY_HPP