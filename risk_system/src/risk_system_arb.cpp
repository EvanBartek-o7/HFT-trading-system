#include "risk_system_arb.hpp"
#include <iostream>
#include <cmath>
#include <algorithm>

// ── Constructor / Destructor ──────────────────────────────────────────────────

RiskSystemArb::RiskSystemArb(StrategyArb&      strat,
                             OrderEntryClient& oe,
                             ArbRiskLimits     limits,
                             PNLTracker&       pnl)
    : strat_(strat)
    , oe_(oe)
    , limits_(limits)
    , pnl_(pnl)
    , second_window_start_(std::chrono::steady_clock::now())
{
    bbo_.fill({0, 0, false});
}

RiskSystemArb::~RiskSystemArb() = default;

// ── wire_callbacks ────────────────────────────────────────────────────────────
//
// Chains into the existing OEClient callbacks rather than replacing them,
// so multiple subscribers (logging, PNL, strategy) can all coexist.

void RiskSystemArb::wire_callbacks(
        const std::array<uint32_t, NUM_UNDERLYING>& underlying_ids,
        uint32_t etf_symbol_id)
{
    // Capture previous callbacks so we can chain them
    auto prev_fill   = oe_.callbacks.on_fill;
    auto prev_reject = oe_.callbacks.on_reject;
    auto prev_closed = oe_.callbacks.on_closed;

    oe_.callbacks.on_fill = [this, prev_fill,
                              underlying_ids, etf_symbol_id](const order_fill& f) {
        if (shutdown_triggered_ && !closing_mode_) return;

        // Route fill to strategy
        strat_.on_fill(f.order_id,
            static_cast<uint32_t>(f.quantity),
            Price(static_cast<int32_t>(f.price)));

        // Determine side from the tracked order
        const TrackedOrder* tracked = oe_.getOrder(f.order_id);
        SIDE side = (tracked) ? tracked->side : SIDE::BUY;
        pnl_.on_fill(side,
                static_cast<uint32_t>(f.quantity),
                static_cast<int32_t>(f.price));

        checkShutdownConditions();

        if (prev_fill) prev_fill(f);
    };

    oe_.callbacks.on_reject = [this, prev_reject](const order_reject& r) {
        std::cerr << "[ARB RISK] Order rejected: order_id=" << r.order_id
                  << " reason=" << static_cast<int>(r.reject_reason) << "\n";
        if (prev_reject) prev_reject(r);
    };

    oe_.callbacks.on_closed = [this, prev_closed](const order_closed& c) {
        // Closed = cancelled or fully filled — no risk action needed,
        // but log it for debugging
        std::cout << "[ARB RISK] Order closed: order_id=" << c.order_id << "\n";
        if (prev_closed) prev_closed(c);
    };
}

// ── check_order ───────────────────────────────────────────────────────────────

bool RiskSystemArb::check_order(SIDE side, uint32_t qty, int32_t price) {
    if (shutdown_triggered_ && !closing_mode_) {
        std::cerr << "[ARB RISK] BLOCKED: strategy is shutdown\n";
        return false;
    }

    if (qty == 0 || qty > limits_.max_order_qty) {
        std::cerr << "[ARB RISK] BLOCKED: qty=" << qty
                  << " outside [1, " << limits_.max_order_qty << "]\n";
        return false;
    }

    if (price < limits_.min_price || price > limits_.max_price) {
        std::cerr << "[ARB RISK] BLOCKED: price=" << price
                  << " outside [" << limits_.min_price
                  << ", " << limits_.max_price << "]\n";
        return false;
    }

    // Only apply rate limit and PNL floor when no cycle is open.
    // Mid-cycle exit orders must always go through — blocking them
    // causes unhedged positions that can't be unwound.
    if (strat_.get_open_basket_count() == 0) {
        if (!checkRateLimit()) {
            std::cerr << "[ARB RISK] BLOCKED: rate limit ("
                      << limits_.max_orders_per_second << "/s) exceeded\n";
            return false;
        }

        if (!closing_mode_ && pnl_.get_total_pnl() < limits_.shutdown_min_pnl) {
            std::cerr << "[ARB RISK] BLOCKED: P&L floor breached pnl="
                      << pnl_.get_total_pnl() << "\n";
            shutdown();
            return false;
        }
    }

    ++orders_this_second_;
    return true;
}

// ── on_cycle_open ─────────────────────────────────────────────────────────────

bool RiskSystemArb::on_cycle_open(int64_t estimated_entry_cost) {
    if (shutdown_triggered_) return false;

    if (open_cycles_ >= limits_.max_open_cycles) {
        std::cerr << "[ARB RISK] BLOCKED cycle open: max_open_cycles="
                  << limits_.max_open_cycles << " reached\n";
        return false;
    }

    if (committed_capital_ + estimated_entry_cost > limits_.max_capital_at_risk) {
        std::cerr << "[ARB RISK] BLOCKED cycle open: capital_at_risk would be "
                  << (committed_capital_ + estimated_entry_cost)
                  << " > limit " << limits_.max_capital_at_risk << "\n";
        return false;
    }

    ++open_cycles_;
    committed_capital_ += estimated_entry_cost;

    std::cout << "[ARB RISK] Cycle opened: open=" << open_cycles_
              << " capital_at_risk=" << committed_capital_ << "\n";
    return true;
}

// ── on_cycle_close ────────────────────────────────────────────────────────────

void RiskSystemArb::on_cycle_close(int64_t committed_capital, int64_t realised_pnl) {
    if (open_cycles_ > 0)       --open_cycles_;
    committed_capital_ = std::max(int64_t{0}, committed_capital_ - committed_capital);
    realised_pnl_      += realised_pnl;

    std::cout << "[ARB RISK] Cycle closed: pnl=" << realised_pnl
              << " cumulative_pnl=" << realised_pnl_
              << " open=" << open_cycles_
              << " capital_at_risk=" << committed_capital_ << "\n";

    checkShutdownConditions();
}

// ── update_market ─────────────────────────────────────────────────────────────

void RiskSystemArb::update_market(uint32_t symbol, int32_t best_bid, int32_t best_ask) {
    if (symbol >= MAX_SYMBOL_ID) return;
    bbo_[symbol].best_bid = best_bid;
    bbo_[symbol].best_ask = best_ask;
    bbo_[symbol].valid    = true;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void RiskSystemArb::cancel_all_orders() {
    strat_.cancel_all_orders();
    oe_.cancel_all_orders();
}

void RiskSystemArb::shutdown() {
    if (shutdown_triggered_) return;
    shutdown_triggered_ = true;
    std::cerr << "[ARB RISK] EMERGENCY SHUTDOWN triggered\n";
    cancel_all_orders();
    strat_.shutdown();
}

void RiskSystemArb::enter_closing_mode() {
    closing_mode_ = true;
    std::cout << "[ARB RISK] Entered closing mode — P&L shutdown suppressed\n";
}

// ── Internal: rate limiter ────────────────────────────────────────────────────

bool RiskSystemArb::checkRateLimit() {
    auto now     = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                       now - second_window_start_).count();

    if (elapsed >= 1) {
        std::cout << "[ARB RISK] Rate window: " << orders_this_second_
                  << " orders in last second\n";
        orders_this_second_  = 0;
        second_window_start_ = now;
    }

    return orders_this_second_ < limits_.max_orders_per_second;
}

// ── Internal: fat-finger price band ──────────────────────────────────────────

bool RiskSystemArb::checkPriceBand(SIDE side, int32_t price, uint32_t symbol) const {
    if (symbol >= MAX_SYMBOL_ID) return true;
    const BBO& bbo = bbo_[symbol];
    if (!bbo.valid) return true;  // No data yet — let it through

    double reference = (side == SIDE::BUY)
                     ? static_cast<double>(bbo.best_ask)
                     : static_cast<double>(bbo.best_bid);

    if (reference <= 0.0) return true;

    double deviation = std::abs(static_cast<double>(price) - reference) / reference;
    if (deviation > limits_.max_price_bands) {
        std::cerr << "[ARB RISK] Fat-finger: price=" << price
                  << " reference=" << reference
                  << " deviation=" << deviation
                  << " > limit=" << limits_.max_price_bands << "\n";
        return false;
    }
    return true;
}

// ── Internal: shutdown condition check ───────────────────────────────────────

void RiskSystemArb::checkShutdownConditions() {
    if (shutdown_triggered_ || closing_mode_) return;

    // Don't check PNL mid-cycle — unrealised loss from open legs is expected
    if (strat_.get_open_basket_count() > 0) return;

    if (pnl_.get_total_pnl() < limits_.shutdown_min_pnl) {
        std::cerr << "[ARB RISK] P&L floor breached: pnl=" << pnl_.get_total_pnl()
                  << " < limit=" << limits_.shutdown_min_pnl << "\n";
        shutdown();
    }
}