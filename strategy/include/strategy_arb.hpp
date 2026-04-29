#pragma once
#ifndef STRATEGY_ARB_HPP
#define STRATEGY_ARB_HPP

#include <cstdint>
#include <array>
#include <vector>
#include <optional>
#include <functional>
#include <unordered_map>
#include <string>
#include "types.hpp"
#include "orderBook.hpp"
#include "update_position.hpp"
#include "oe_client.hpp"
#include "track_exposure.hpp"

// ── Constants ─────────────────────────────────────────────────────────────────

static constexpr uint32_t NUM_UNDERLYING = 10;

// Symbol IDs per NDFEX ETF Service API
static constexpr std::array<uint32_t, NUM_UNDERLYING> UNDERLYING_IDS = {
    3,  // KNAN
    4,  // STED
    5,  // FISH
    6,  // DILN
    7,  // SORN
    8,  // RYAN
    9,  // LYON
    10, // WLSH
    11, // LEWI
    12  // BDIN
};
static constexpr uint32_t ETF_SYMBOL_ID = 13; // UNDY

// ── Parameters ────────────────────────────────────────────────────────────────

struct StatArbParams {
    uint32_t basket_qty;          // Shares per arb cycle (all legs)
    double   min_spread_ticks;    // Minimum profit in underlying ticks (tick=5) before firing
    uint32_t max_open_baskets;    // Max simultaneous in-flight cycles
    uint32_t stale_ticks;         // Ticks of drift before refreshing a resting exit order

    // ETF service credentials
    std::string etf_service_url;  // e.g. "http://129.74.160.245:5000"
    std::string team_name;
    std::string password;
};

// ── Arb direction ─────────────────────────────────────────────────────────────

enum class ArbDirection {
    CREATION,    // Buy 10 underlyings → POST /create → sell UNDY
    REDEMPTION   // Buy UNDY → POST /redeem → sell 10 underlyings
};

// ── Per-cycle state ───────────────────────────────────────────────────────────

struct BasketCycle {
    ArbDirection direction;

    // Entry leg — underlying bids (CREATION) or ETF bid (REDEMPTION)
    std::array<uint64_t, NUM_UNDERLYING> underlying_bid_ids{};
    std::array<Price,    NUM_UNDERLYING> underlying_bid_prices{};
    std::array<bool,     NUM_UNDERLYING> underlying_bids_filled{};

    uint64_t etf_bid_id     = 0;
    Price    etf_bid_price{0};
    bool     etf_bid_filled = false;

    // Conversion
    bool conversion_called   = false;
    bool conversion_complete = false;

    // Exit leg — ETF ask (CREATION) or underlying asks (REDEMPTION)
    uint64_t etf_ask_id    = 0;
    Price    etf_ask_price{0};
    bool     etf_ask_filled = false;

    std::array<uint64_t, NUM_UNDERLYING> underlying_ask_ids{};
    std::array<Price,    NUM_UNDERLYING> underlying_ask_prices{};
    std::array<bool,     NUM_UNDERLYING> underlying_asks_filled{};

    bool complete = false;
};

// ── StrategyArb ───────────────────────────────────────────────────────────────

class StrategyArb {
public:
    StrategyArb(OrderEntryClient& oe,
                StatArbParams     params,
                ExposureTracker&  exposure,
                PositionTracker&  pos);
    ~StrategyArb();

    // ── Market data ───────────────────────────────────────────────────────────

    // Call on every update for symbol IDs 3-12 (the 10 underlying dorms)
    void on_underlying_update(uint32_t symbol, const OrderBook& book);

    // Call on every update for UNDY (symbol 13)
    void on_etf_update(const OrderBook& etf_book);

    // ── Fill callback — wire to oe_.callbacks.on_fill in main ─────────────────
    void on_fill(uint64_t order_id, uint32_t filled_qty, Price fill_price);

    // ── Lifecycle ─────────────────────────────────────────────────────────────
    void cancel_all_orders();
    void shutdown();

    // ── Risk gate — same interface as original Strategy for compatibility ──────
    void setOrderGate(std::function<bool(SIDE, uint32_t, int32_t)> gate) {
        order_gate_ = std::move(gate);
    }

    // ── Diagnostics ───────────────────────────────────────────────────────────
    uint32_t get_open_basket_count() const { return open_baskets_; }
    int32_t  get_position()          const { return position_.getPosition().raw(); }

    // Current spread signals in raw price units (positive = arb exists)
    std::optional<double> creation_spread()   const;
    std::optional<double> redemption_spread() const;

private:
    OrderEntryClient& oe_;
    StatArbParams     params_;
    ExposureTracker&  exposure_;
    PositionTracker&  position_;
    bool              shutdown_;

    std::function<bool(SIDE, uint32_t, int32_t)> order_gate_;

    // ── BBO cache ─────────────────────────────────────────────────────────────

    struct BBO {
        Price best_bid{0};
        Price best_ask{0};
        bool  valid = false;
    };

    std::array<BBO, NUM_UNDERLYING> underlying_bbo_{};
    BBO                             etf_bbo_{};

    // ── Active cycles ─────────────────────────────────────────────────────────

    std::vector<BasketCycle> active_cycles_;
    uint32_t                 open_baskets_;

    // Passive bid state: at most one resting bid on either the ETF or the basket
    int32_t passive_cycle_idx_   = -1;    // index into active_cycles_, or -1
    bool    passive_side_is_etf_ = false; // true = passive ETF bid, false = basket bids

    // Fill routing: order_id → (cycle index, leg, stock index)
    struct OrderRef {
        uint32_t cycle_idx;
        enum class Leg { UNDERLYING_BID, ETF_BID, ETF_ASK, UNDERLYING_ASK } leg;
        uint32_t stock_idx;
    };
    std::unordered_map<uint64_t, OrderRef> order_registry_;

    // ── Internal helpers ──────────────────────────────────────────────────────

    void evaluateArb();
    void openCycle(ArbDirection dir);
    void postEntryOrders(uint32_t cycle_idx);
    void handleFill(const OrderRef& ref, BasketCycle& cycle,
                    uint32_t filled_qty, Price fill_price);
    void postExitOrders(uint32_t cycle_idx);

    // Synchronous HTTP POST to /create or /redeem; returns true on success
    bool callEtfService(BasketCycle& cycle);

    void checkCycleComplete(uint32_t cycle_idx);
    void onCycleComplete(uint32_t cycle_idx);
    void onCycleAbort(uint32_t cycle_idx);
    void cancelCycle(uint32_t cycle_idx);

    // Refresh stale resting exit orders when a new BBO arrives for that symbol
    void advanceActiveCycles(uint32_t symbol, const OrderBook& book);

    // Passive bid management: rest a bid on the cheaper side (ETF or basket)
    void managePassiveBids();
    void postPassiveEntryOrders(uint32_t cycle_idx);
    void cancelPassiveCycle();

    int   underlyingIndex(uint32_t symbol)            const;
    bool  allBBOsValid()                              const;
    bool  allUnderlyingBidsFilled(const BasketCycle&) const;
    Price sumUnderlyingAsks()                         const;
    Price sumUnderlyingBids()                         const;
};

#endif // STRATEGY_ARB_HPP