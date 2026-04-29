#pragma once
#ifndef RISK_SYSTEM_ARB_HPP
#define RISK_SYSTEM_ARB_HPP

#include <cstdint>
#include <chrono>
#include <array>
#include "types.hpp"
#include "update_position.hpp"
#include "track_PNL.hpp"
#include "oe_client.hpp"
#include "strategy_arb.hpp"

// ── ArbRiskLimits ─────────────────────────────────────────────────────────────
//
// Stripped-down limits relevant to a multi-leg arb strategy.
// Per-symbol position/exposure limits from RiskLimits are replaced by
// cycle-level and aggregate limits that reflect the hedged nature of the arb.
// ─────────────────────────────────────────────────────────────────────────────
struct ArbRiskLimits {
    // (a) Order-level sanity checks
    uint32_t max_order_qty;         // Max qty on any single order (fat-finger guard)
    int32_t  min_price;             // Absolute price floor — reject orders below this
    int32_t  max_price;             // Absolute price ceiling — reject orders above this
    double   max_price_bands;       // Fat-finger: max fractional deviation from best BBO
                                    // e.g. 0.05 = reject if price > 1.05 * best_ask

    // (b) Cycle-level limits
    uint32_t max_open_cycles;       // Hard cap on simultaneous in-flight arb cycles
                                    // Should match StatArbParams::max_open_baskets
    int64_t  max_capital_at_risk;   // Max total raw price units committed across all
                                    // open entry orders (sum of entry prices * qty).
                                    // Guards against runaway cycle accumulation.

    // (c) Rate limiting
    uint32_t max_orders_per_second; // Max orders (new + cancel) in any 1-second window

    // (d) Unhedged leg guard
    //     After entry fills but before /create or /redeem returns, the strategy
    //     holds an unhedged position. If the conversion call fails, this is the
    //     maximum |position| we tolerate before triggering emergency shutdown.
    int32_t  max_unhedged_position; // Across all symbols combined (absolute value sum)

    // (e) P&L floor — emergency stop
    int64_t  shutdown_min_pnl;      // Kill switch: shutdown if realised P&L drops below this
};

// ── RiskSystemArb ─────────────────────────────────────────────────────────────
class RiskSystemArb {
public:
    RiskSystemArb(StrategyArb&      strat,
                  OrderEntryClient& oe,
                  ArbRiskLimits     limits,
                  PNLTracker&       pnl);
    ~RiskSystemArb();

    // ── Callbacks ─────────────────────────────────────────────────────────────

    // Wire fill/ack/reject callbacks on the OE client.
    // Call once after constructing, before the main loop starts.
    // Routes fills to StrategyArb::on_fill and updates PNLTracker.
    // symbol_ids: all 11 symbols this strategy trades (10 underlyings + ETF).
    void wire_callbacks(const std::array<uint32_t, NUM_UNDERLYING>& underlying_ids,
                        uint32_t etf_symbol_id);

    // ── Order gate ────────────────────────────────────────────────────────────

    // Pre-order check — wire this to StrategyArb::setOrderGate.
    // Checks (a) fat-finger, (b) capital-at-risk, (c) rate limit, (d) P&L floor.
    // Returns true if the order is allowed.
    bool check_order(SIDE side, uint32_t qty, int32_t price);

    // ── Cycle accounting ──────────────────────────────────────────────────────

    // Call when a new cycle opens (before entry orders are sent).
    // Returns false if opening the cycle would breach max_open_cycles or
    // max_capital_at_risk — StrategyArb should abort the cycle if this returns false.
    bool on_cycle_open(int64_t estimated_entry_cost);

    // Call when a cycle completes or aborts.
    // committed_capital: the entry cost that was registered in on_cycle_open.
    // realised_pnl: positive = profit, negative = loss (in raw price units * qty).
    void on_cycle_close(int64_t committed_capital, int64_t realised_pnl);

    // ── Market data ───────────────────────────────────────────────────────────

    // Update best BBO for a symbol — used for fat-finger price-band checks.
    void update_market(uint32_t symbol, int32_t best_bid, int32_t best_ask);

    // ── Lifecycle ─────────────────────────────────────────────────────────────

    void cancel_all_orders();
    void shutdown();

    // Suppress P&L-triggered emergency shutdown during the closing/flatten phase.
    void enter_closing_mode();

    // ── State queries ─────────────────────────────────────────────────────────

    bool     is_shutdown()           const { return shutdown_triggered_; }
    uint32_t open_cycle_count()      const { return open_cycles_; }
    int64_t  committed_capital()     const { return committed_capital_; }
    int64_t  realised_pnl()          const { return realised_pnl_; }

private:
    StrategyArb&      strat_;
    OrderEntryClient& oe_;
    ArbRiskLimits     limits_;
    PNLTracker&       pnl_;

    // ── Cycle state ───────────────────────────────────────────────────────────
    uint32_t open_cycles_       = 0;
    int64_t  committed_capital_ = 0;  // Sum of entry costs across all open cycles
    int64_t  realised_pnl_      = 0;  // Running total across completed cycles

    // ── Rate limiter ──────────────────────────────────────────────────────────
    uint32_t                               orders_this_second_ = 0;
    std::chrono::steady_clock::time_point  second_window_start_;

    // ── BBO cache for fat-finger checks ──────────────────────────────────────
    // Indexed by symbol ID directly (sparse but simple — IDs are 1-13)
    static constexpr uint32_t MAX_SYMBOL_ID = 14;
    struct BBO {
        int32_t best_bid = 0;
        int32_t best_ask = 0;
        bool    valid    = false;
    };
    std::array<BBO, MAX_SYMBOL_ID> bbo_{};

    // ── Shutdown state ────────────────────────────────────────────────────────
    bool shutdown_triggered_ = false;
    bool closing_mode_       = false;  // True during flatten phase

    // ── Internal helpers ──────────────────────────────────────────────────────

    // Returns true if the rate limit window allows one more order.
    // Rolls the window and resets the counter when a new second begins.
    bool checkRateLimit();

    // Returns true if price is within max_price_bands of the best BBO
    // for the relevant side. Skips the check if no BBO is available yet.
    bool checkPriceBand(SIDE side, int32_t price, uint32_t symbol) const;

    // Evaluate P&L floor and unhedged position; trigger emergency shutdown if breached.
    void checkShutdownConditions();
};

#endif // RISK_SYSTEM_ARB_HPP