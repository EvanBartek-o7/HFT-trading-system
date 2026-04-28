#include "strategy.hpp"
#include <iostream>
#include <cmath>
#include <algorithm>

// ── Constructor / Destructor ──────────────────────────────────────────────────

Strategy::Strategy(PositionTracker& pos, OrderEntryClient& oe, MMParams params, ExposureTracker& exposure)
    : position_(pos)
    , oe_(oe)
    , params_(params)
    , exposure_(exposure)
    , shutdown_(false)        
    , rng_(std::random_device{}())
{}

Strategy::~Strategy() {}

// ── Main entry point ──────────────────────────────────────────────────────────

void Strategy::on_market_update(uint32_t symbol, const OrderBook& book,
                                double slope, uint32_t bid_depth, uint32_t ask_depth,
                                uint32_t qty) {
    if (shutdown_) return;

    // Not enough liquidity — pull quotes and wait
    if (bid_depth + ask_depth < params_.min_book_qty) {
        cancelQuotes(symbol);
        return;
    }

    // Get best bid/ask
    const auto& bids = book.getBids();
    const auto& asks = book.getAsks();
    if (bids.empty() || asks.empty()) {
        cancelQuotes(symbol);
        return;
    }

    Price best_bid = bids.begin()->first;
    Price best_ask = asks.begin()->first;

    // Quantity-weighted
    Price raw_mid = calcWeightedMid(book);

    // Adjust mid using the caller-supplied slope
    Price adj_mid = adjustMid(raw_mid, slope);

    // Compute edge from current position
    int32_t  pos  = static_cast<int32_t>(position_.getPosition().raw());
    uint32_t edge = calcEdge(pos);

    // Build raw bid/ask around adjusted mid
    Price raw_bid = Price(adj_mid.raw() > edge ? adj_mid.raw() - edge : 1);
    Price raw_ask = Price(adj_mid.raw() + edge);

    // Apply position skew
    auto [skewed_bid, skewed_ask] = applySkew(raw_bid, raw_ask, pos);

    // Aggressive flatten: if position has been at or beyond flatten_threshold for
    // flatten_hold_secs, cross the spread with flatten_qty to unwind gradually.
    if (params_.flatten_threshold > 0
            && std::abs(pos) >= static_cast<int32_t>(params_.flatten_threshold)) {
        auto now = std::chrono::steady_clock::now();
        auto& since = flatten_since_[symbol];
        if (since == std::chrono::steady_clock::time_point{}) since = now;

        auto held_secs = std::chrono::duration_cast<std::chrono::seconds>(now - since).count();
        if (held_secs >= static_cast<int64_t>(params_.flatten_hold_secs)) {
            uint32_t cross_qty = params_.flatten_qty > 0 ? params_.flatten_qty : qty;
            std::cout << "[FLATTEN] " << symbol << " pos=" << pos
                      << " held=" << held_secs << "s — crossing spread qty=" << cross_qty << "\n";
            if (pos > 0)
                skewed_ask = best_bid;   // sell at best bid → instant fill
            else
                skewed_bid = best_ask;   // buy at best ask → instant fill
            qty = cross_qty;
        }
    } else {
        flatten_since_.erase(symbol);  // position improved — reset the timer
    }

    // Check if existing quotes are stale — if not, leave them
    auto it = quotes_.find(symbol);
    if (it != quotes_.end()) {
        bool bid_stale = isStale(it->second.bid_price, skewed_bid);
        bool ask_stale = isStale(it->second.ask_price, skewed_ask);
        if (!bid_stale && !ask_stale) {
            return;  // quotes still good, no action needed
        }
    }

    std::cout << "[STRATEGY] best_bid=" << best_bid.raw()
          << " best_ask=" << best_ask.raw()
          << " our_bid=" << skewed_bid.raw()
          << " our_ask=" << skewed_ask.raw() << "\n";

    // Post new two-sided quote (postQuote also fires slop if enabled)
    postQuote(symbol, skewed_bid, skewed_ask, qty);
}

// ── Depth sampling ────────────────────────────────────────────────────────────

std::pair<uint32_t, uint32_t> Strategy::sampleDepth(const OrderBook& book) const {
    uint32_t bid_depth = 0;
    uint32_t ask_depth = 0;
    uint32_t levels    = 0;

    for (const auto& [price, level] : book.getBids()) {
        if (levels++ >= params_.depth_levels) break;
        bid_depth += level.total_quantity.raw();
    }

    levels = 0;
    for (const auto& [price, level] : book.getAsks()) {
        if (levels++ >= params_.depth_levels) break;
        ask_depth += level.total_quantity.raw();
    }

    return {bid_depth, ask_depth};
}

// ── Slope signal ──────────────────────────────────────────────────────────────

double Strategy::calcSlope(uint32_t bid_depth, uint32_t ask_depth) const {
    uint32_t total = bid_depth + ask_depth;
    if (total == 0) return 0.0;
    return (static_cast<double>(bid_depth) - static_cast<double>(ask_depth))
           / static_cast<double>(total);
}

// ── Weighted mid ──────────────────────────────────────────────────────────────

Price Strategy::calcWeightedMid(const OrderBook& book) const {
    auto [bid_qty, bid_price, ask_qty, ask_price] = book.getBestBidAsk();

    uint32_t bq = bid_qty.raw();
    uint32_t aq = ask_qty.raw();
    uint32_t total = bq + aq;

    if (total == 0)
        return Price((bid_price.raw() + ask_price.raw()) / 2);

    // Weight mid toward the side with LESS size:
    // heavy ask side → mid pulls toward bid (bearish)
    // heavy bid side → mid pulls toward ask (bullish)
    uint32_t weighted = (bid_price.raw() * aq + ask_price.raw() * bq) / total;
    return Price(weighted);
}

// ── Mid adjustment ────────────────────────────────────────────────────────────

Price Strategy::adjustMid(Price raw_mid, double slope) const {
    if (std::abs(slope) < params_.slope_threshold) return raw_mid;

    int32_t shift    = static_cast<int32_t>(slope * params_.slope_factor * raw_mid.raw());
    int32_t adjusted = static_cast<int32_t>(raw_mid.raw()) + shift;
    return Price(adjusted > 0 ? static_cast<uint32_t>(adjusted) : 1);
}

// ── Qty sizing ────────────────────────────────────────────────────────────────

uint32_t Strategy::calcQty(uint32_t total_depth) const {
    uint32_t scaled = params_.base_qty + (total_depth / params_.min_book_qty);
    return std::clamp(scaled, params_.base_qty, params_.max_qty);
}

// ── Edge sizing ───────────────────────────────────────────────────────────────

uint32_t Strategy::calcEdge(int32_t pos) const {
    int32_t excess = std::abs(pos) - params_.skew_threshold;
    if (excess <= 0) return params_.min_edge;

    uint32_t widened = params_.min_edge
                 + static_cast<uint32_t>(std::round(excess * params_.skew_factor));
    return std::clamp(widened, params_.min_edge, params_.max_edge);
}

// ── Position skew ─────────────────────────────────────────────────────────────

std::pair<Price, Price> Strategy::applySkew(Price bid, Price ask, int32_t pos) const {
    if (std::abs(pos) < params_.skew_threshold) return {bid, ask};

    int32_t excess = std::abs(pos) - params_.skew_threshold;
    int32_t shift  = static_cast<int32_t>(std::round(excess * params_.skew_factor));

    if (pos > 0) {
        // Long — skew quotes down to encourage selling
        uint32_t new_bid = bid.raw() > static_cast<uint32_t>(shift) ? bid.raw() - shift : 1;
        uint32_t new_ask = std::max(ask.raw() - static_cast<uint32_t>(shift),
                                    new_bid + params_.min_edge);
        return {Price(new_bid), Price(new_ask)};
    } else {
        // Short — move entire quote up but compress ask toward mid
        // int32_t half = shift / 2;
        // return {Price(bid.raw() + shift), Price(ask.raw() + half)};
        int32_t half = shift / 2;
        return {Price(bid.raw() + shift), Price(ask.raw() + half)};
    }
}

// ── Quote posting ─────────────────────────────────────────────────────────────

void Strategy::postQuote(uint32_t symbol, Price bid, Price ask, uint32_t qty) {
    // Round bid DOWN and ask UP to the nearest valid tick so the exchange accepts them.
    if (params_.tick_size > 1) {
        uint32_t t = params_.tick_size;
        bid = Price((bid.raw() / t) * t);
        ask = Price(((ask.raw() + t - 1) / t) * t);
    }

    // Ensure we're not crossing the spread or posting invalid prices
    if (bid.raw() == 0 || ask.raw() == 0 || bid.raw() >= ask.raw()) {
        std::cerr << "[STRATEGY] Invalid quote prices bid=" << bid.raw()
                  << " ask=" << ask.raw() << ", skipping\n";
        return;
    }

    // Clamp each side's qty to remaining exposure/position headroom
    uint32_t bid_qty = qty;
    uint32_t ask_qty = qty;
    if (qty_cap_) {
        bid_qty = std::min(qty, qty_cap_(SIDE::BUY));
        ask_qty = std::min(qty, qty_cap_(SIDE::SELL));
    }
    if (bid_qty == 0 && ask_qty == 0) return;  // no headroom on either side

    cancelQuotes(symbol);

    // Gate each side through the risk check. Store Price(0) for any side that
    // was blocked so the staleness check forces a re-attempt next tick.
    uint64_t bid_id     = 0;
    uint64_t ask_id     = 0;
    Price    stored_bid = Price(0);
    Price    stored_ask = Price(0);

    if (bid_qty > 0 && (!order_gate_ || order_gate_(SIDE::BUY, bid_qty, static_cast<int32_t>(bid.raw())))) {
        bid_id     = oe_.sendNewOrder(symbol, SIDE::BUY, bid_qty, bid.raw());
        stored_bid = bid;
    }
    if (ask_qty > 0 && (!order_gate_ || order_gate_(SIDE::SELL, ask_qty, static_cast<int32_t>(ask.raw())))) {
        ask_id     = oe_.sendNewOrder(symbol, SIDE::SELL, ask_qty, ask.raw());
        stored_ask = ask;
    }

    quotes_[symbol] = Quotes{bid_id, ask_id, stored_bid, stored_ask};

    std::cout << "[STRATEGY] Posted quote symbol=" << symbol
              << " bid=" << bid.raw() << " ask=" << ask.raw()
              << " bid_qty=" << bid_qty << " ask_qty=" << ask_qty << "\n";

    // Fire noise orders alongside every real quote
    if (params_.slop_enabled) {
        postSlop(symbol, bid, ask);
    }
}

// ── Slop ──────────────────────────────────────────────────────────────────────

void Strategy::postSlop(uint32_t symbol, Price real_bid, Price real_ask) {
    // Each side gets an independent random offset and qty so the two orders
    // look unrelated to an observer reconstructing the book.
    uint32_t bid_ticks = randRange(params_.slop_min_ticks, params_.slop_max_ticks);
    uint32_t ask_ticks = randRange(params_.slop_min_ticks, params_.slop_max_ticks);
    uint32_t bid_qty   = randRange(params_.slop_min_qty,   params_.slop_max_qty);
    uint32_t ask_qty   = randRange(params_.slop_min_qty,   params_.slop_max_qty);

    // Slop bid sits below the real bid; slop ask sits above the real ask
    uint32_t slop_bid_price = real_bid.raw() > bid_ticks ? real_bid.raw() - bid_ticks : 1;
    uint32_t slop_ask_price = real_ask.raw() + ask_ticks;

    if (!order_gate_ || order_gate_(SIDE::BUY,  bid_qty, static_cast<int32_t>(slop_bid_price)))
        oe_.sendNewOrder(symbol, SIDE::BUY,  bid_qty, slop_bid_price);
    if (!order_gate_ || order_gate_(SIDE::SELL, ask_qty, static_cast<int32_t>(slop_ask_price)))
        oe_.sendNewOrder(symbol, SIDE::SELL, ask_qty, slop_ask_price);

    std::cout << "[SLOP] symbol=" << symbol
              << " bid=" << slop_bid_price << " (qty=" << bid_qty << ")"
              << " ask=" << slop_ask_price << " (qty=" << ask_qty << ")\n";
}

uint32_t Strategy::randRange(uint32_t lo, uint32_t hi) const {
    std::uniform_int_distribution<uint32_t> dist(lo, hi);
    return dist(rng_);
}

// ── Staleness check ───────────────────────────────────────────────────────────

bool Strategy::isStale(Price our_price, Price market_price) const {
    int32_t diff = static_cast<int32_t>(our_price.raw())
                 - static_cast<int32_t>(market_price.raw());
    return static_cast<uint32_t>(std::abs(diff)) > params_.stale_ticks;
}

// ── Quote cancellation ────────────────────────────────────────────────────────

void Strategy::cancelQuotes(uint32_t symbol) {
    auto it = quotes_.find(symbol);
    if (it == quotes_.end()) return;

    if (it->second.bid_id != 0) {
        const TrackedOrder* o = oe_.getOrder(it->second.bid_id);
        if (o && (o->state == OrderState::LIVE || 
                  o->state == OrderState::PARTIALLY_FILLED ||
                  o->state == OrderState::PENDING)) {
            oe_.sendDeleteOrder(it->second.bid_id);
        }
    }

    if (it->second.ask_id != 0) {
        const TrackedOrder* o = oe_.getOrder(it->second.ask_id);
        if (o && (o->state == OrderState::LIVE || 
                  o->state == OrderState::PARTIALLY_FILLED ||
                  o->state == OrderState::PENDING)) {
            oe_.sendDeleteOrder(it->second.ask_id);
        }
    }

    quotes_.erase(it);
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void Strategy::cancel_all_orders() {
    oe_.cancel_all_orders();
    quotes_.clear();
}

void Strategy::shutdown() {
    shutdown_ = true;         // ← add this before cancelling
    cancel_all_orders();
}