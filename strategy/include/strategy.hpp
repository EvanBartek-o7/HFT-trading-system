#pragma once
#ifndef STRATEGY_HPP
#define STRATEGY_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include <random>
#include <unordered_map>
#include <functional>
#include <chrono>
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

    // Slope — measures book imbalance / pressure, used to tilt mid estimate
    double   slope_factor;      // Weight applied to bid/ask depth imbalance when adjusting mid
    double   slope_threshold;   // Minimum imbalance ratio to act on (e.g. 0.2 = 20% imbalance)

    // Spread
    uint32_t tick_size;         // Exchange minimum price increment — all prices rounded to this
    uint32_t min_edge;          // Minimum half-spread in ticks (never quote tighter than this)
    uint32_t max_edge;          // Maximum half-spread in ticks
    uint32_t stale_ticks;       // Requote if our price drifts more than this from market

    // Aggressive flatten — when |position| >= flatten_threshold for flatten_hold_secs
    // consecutive seconds, the flattening side posts flatten_qty units at the current
    // BBO (guaranteed fill) instead of waiting passively for the market to come back.
    // Set flatten_threshold=0 to disable entirely.
    uint32_t flatten_threshold;   // |pos| at which the hold timer starts
    uint32_t flatten_hold_secs;   // seconds to wait before going aggressive (0 = instant)
    uint32_t flatten_qty;         // units per aggressive order (0 = use normal qty)

    // Slop — randomised noise orders placed just outside real quotes to obscure strategy
    bool     slop_enabled;      // Master switch
    uint32_t slop_min_ticks;    // Min extra ticks beyond real quote price (e.g. 1)
    uint32_t slop_max_ticks;    // Max extra ticks beyond real quote price (e.g. 3)
    uint32_t slop_min_qty;      // Min qty per slop order
    uint32_t slop_max_qty;      // Max qty per slop order
};

// ── Strategy ──────────────────────────────────────────────────────────────────
class Strategy {
public:
    Strategy(PositionTracker& pos, OrderEntryClient& oe, MMParams params, ExposureTracker& exposure);
    ~Strategy();

    Quantity get_total_qty_bought() { return position_.getTotalQtyBought(); }
    Quantity get_total_qty_sold()   { return position_.getTotalQtySold(); }
    Quantity get_position()         { return position_.getPosition(); }

    // Main entry point — call once per live market data packet per symbol.
    // Caller pre-computes slope, depth, and qty before calling.
    //
    //   slope     : bid/ask imbalance in [-1, 1]; positive = more bid pressure
    //   bid_depth : total qty across sampled bid levels
    //   ask_depth : total qty across sampled ask levels
    //   qty       : desired order size for this update
    void on_market_update(uint32_t symbol, const OrderBook& book,
                          double slope, uint32_t bid_depth, uint32_t ask_depth,
                          uint32_t qty);

    // Cancel resting quotes for a symbol
    void cancelQuotes(uint32_t symbol);

    void cancel_all_orders();
    void shutdown();

    // Wire a risk gate — called before every outbound order.
    // Signature: (side, qty, price) -> bool (true = allowed).
    // If unset, all orders pass through unchecked.
    void setOrderGate(std::function<bool(SIDE, uint32_t, int32_t)> gate) {
        order_gate_ = std::move(gate);
    }

    // Wire a qty cap — called in postQuote to clamp order size to remaining headroom.
    // Signature: (side) -> max_qty. If unset, no clamping is applied.
    void setQtyCap(std::function<uint32_t(SIDE)> cap) {
        qty_cap_ = std::move(cap);
    }

    // ── Public helpers — callers use these to drive on_market_update ──────────

    // Sample `depth_levels` levels of the book and return total qty on each side
    std::pair<uint32_t, uint32_t> sampleDepth(const OrderBook& book) const;

    // Compute slope signal: (bid_depth - ask_depth) / (bid_depth + ask_depth)
    // Returns value in [-1, 1]. Positive = more buying pressure
    double calcSlope(uint32_t bid_depth, uint32_t ask_depth) const;

    // Compute order qty based on depth signal — more depth = larger size
    uint32_t calcQty(uint32_t total_depth) const;

private:
    PositionTracker&  position_;
    OrderEntryClient& oe_;
    ExposureTracker&  exposure_;
    MMParams          params_;
    bool              shutdown_;
    std::function<bool(SIDE, uint32_t, int32_t)> order_gate_;
    std::function<uint32_t(SIDE)>                qty_cap_;

    mutable std::mt19937 rng_;  // seeded once in constructor, used for slop randomisation

    struct Quotes {
        uint64_t bid_id    = 0;
        uint64_t ask_id    = 0;
        Price    bid_price{0};
        Price    ask_price{0};
    };
    std::unordered_map<uint32_t, Quotes> quotes_;

    // Per-symbol: when did |position| first reach flatten_threshold?
    // Cleared as soon as position drops back below the threshold.
    std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> flatten_since_;

    // ── Internal pricing helpers ──────────────────────────────────────────────

    Price    calcWeightedMid(const OrderBook& book) const;
    Price    adjustMid(Price raw_mid, double slope) const;
    uint32_t calcEdge(int32_t position) const;
    std::pair<Price, Price> applySkew(Price bid, Price ask, int32_t position) const;
    void     postQuote(uint32_t symbol, Price bid, Price ask, uint32_t qty);
    bool     isStale(Price our_price, Price market_price) const;

    // ── Slop ──────────────────────────────────────────────────────────────────

    // Fire two noise orders (one per side) placed randomly 1–3 ticks outside
    // the real quotes. Fire-and-forget — not tracked, never cancelled by us.
    // Called automatically by postQuote when slop_enabled is true.
    void postSlop(uint32_t symbol, Price real_bid, Price real_ask);

    // Draw a random uint32_t in [lo, hi] inclusive
    uint32_t randRange(uint32_t lo, uint32_t hi) const;
};

#endif // STRATEGY_HPP