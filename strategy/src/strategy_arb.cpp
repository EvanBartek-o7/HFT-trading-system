#include "strategy_arb.hpp"
#include <iostream>
#include <sstream>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <numeric>

// ── Constructor / Destructor ──────────────────────────────────────────────────

StrategyArb::StrategyArb(OrderEntryClient& oe,
                         StatArbParams     params,
                         ExposureTracker&  exposure,
                         PositionTracker&  pos)
    : oe_(oe)
    , params_(params)
    , exposure_(exposure)
    , position_(pos)
    , shutdown_(false)
    , open_baskets_(0)
{
    // Mark all BBOs invalid until we receive a real update
    for (auto& bbo : underlying_bbo_) bbo.valid = false;
    etf_bbo_.valid = false;
}

StrategyArb::~StrategyArb() {
    if (!shutdown_) cancel_all_orders();
}

// ── Market data entry points ──────────────────────────────────────────────────

void StrategyArb::on_underlying_update(uint32_t symbol, const OrderBook& book) {
    if (shutdown_) return;

    int idx = underlyingIndex(symbol);
    if (idx < 0) return;  // Not one of our 10 symbols

    auto [bid_qty, bid_price, ask_qty, ask_price] = book.getBestBidAsk();
    if (bid_price.raw() == 0 || ask_price.raw() == 0) return;

    underlying_bbo_[idx].best_bid = bid_price;
    underlying_bbo_[idx].best_ask = ask_price;
    underlying_bbo_[idx].valid    = true;

    // Advance any active cycles whose exit asks on this symbol are stale
    advanceActiveCycles(symbol, book);

    evaluateArb();
}

void StrategyArb::on_etf_update(const OrderBook& etf_book) {
    if (shutdown_) return;

    auto [bid_qty, bid_price, ask_qty, ask_price] = etf_book.getBestBidAsk();
    if (bid_price.raw() == 0 || ask_price.raw() == 0) return;

    etf_bbo_.best_bid = bid_price;
    etf_bbo_.best_ask = ask_price;
    etf_bbo_.valid    = true;

    evaluateArb();
}

// ── Fill callback ─────────────────────────────────────────────────────────────

void StrategyArb::on_fill(uint64_t order_id, uint32_t filled_qty, Price fill_price) {
    auto it = order_registry_.find(order_id);
    if (it == order_registry_.end()) return;

    OrderRef ref = it->second;
    order_registry_.erase(it);

    if (ref.cycle_idx >= active_cycles_.size()) return;
    BasketCycle& cycle = active_cycles_[ref.cycle_idx];
    if (cycle.complete) return;

    handleFill(ref, cycle, filled_qty, fill_price);
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void StrategyArb::cancel_all_orders() {
    for (uint32_t i = 0; i < active_cycles_.size(); ++i)
        cancelCycle(i);
    active_cycles_.clear();
    order_registry_.clear();
    open_baskets_      = 0;
    passive_cycle_idx_ = -1;
}

void StrategyArb::shutdown() {
    shutdown_ = true;
    cancel_all_orders();
}

// ── Spread signals ────────────────────────────────────────────────────────────

std::optional<double> StrategyArb::creation_spread() const {
    if (!allBBOsValid()) return std::nullopt;
    // Spread = ETF best bid - sum of underlying best asks
    // Positive = buying basket and selling ETF is profitable
    int64_t basket_ask = sumUnderlyingAsks().raw();
    int64_t etf_bid    = etf_bbo_.best_bid.raw();
    return static_cast<double>(etf_bid - basket_ask);
}

std::optional<double> StrategyArb::redemption_spread() const {
    if (!allBBOsValid()) return std::nullopt;
    // Spread = sum of underlying best bids - ETF best ask
    // Positive = buying ETF and selling basket is profitable
    int64_t basket_bid = sumUnderlyingBids().raw();
    int64_t etf_ask    = etf_bbo_.best_ask.raw();
    return static_cast<double>(basket_bid - etf_ask);
}

// ── Internal: arb evaluation ──────────────────────────────────────────────────

void StrategyArb::evaluateArb() {
    if (shutdown_) return;
    if (!allBBOsValid()) return;

    // Tick size for UNDY is 10; underlyings are 5.
    // min_spread_ticks is expressed in underlying tick units (5).
    const double tick = 5.0;
    const double min_edge = params_.min_spread_ticks * tick;

    if (open_baskets_ < params_.max_open_baskets) {
        auto cspr = creation_spread();
        if (cspr && *cspr > min_edge) {
            std::cout << "[ARB] Creation opportunity: spread=" << *cspr
                      << " ticks edge=" << (*cspr / tick) << "\n";
            openCycle(ArbDirection::CREATION);
        } else {
            auto rspr = redemption_spread();
            if (rspr && *rspr > min_edge) {
                std::cout << "[ARB] Redemption opportunity: spread=" << *rspr
                          << " ticks edge=" << (*rspr / tick) << "\n";
                openCycle(ArbDirection::REDEMPTION);
            }
        }
    }

    managePassiveBids();
}

// ── Internal: cycle management ────────────────────────────────────────────────

void StrategyArb::openCycle(ArbDirection dir) {
    BasketCycle cycle;
    cycle.direction = dir;

    active_cycles_.push_back(std::move(cycle));
    uint32_t idx = static_cast<uint32_t>(active_cycles_.size() - 1);
    ++open_baskets_;

    std::cout << "[ARB] Opening cycle #" << idx
              << " dir=" << (dir == ArbDirection::CREATION ? "CREATION" : "REDEMPTION") << "\n";

    postEntryOrders(idx);
}

void StrategyArb::postEntryOrders(uint32_t cycle_idx) {
    BasketCycle& cycle = active_cycles_[cycle_idx];

    if (cycle.direction == ArbDirection::CREATION) {
        // Buy all 10 underlyings at their current best ask (marketable limit)
        for (uint32_t i = 0; i < NUM_UNDERLYING; ++i) {
            Price px = underlying_bbo_[i].best_ask;

            if (order_gate_ && !order_gate_(SIDE::BUY, params_.basket_qty, px.raw())) {
                std::cerr << "[ARB] Order gate blocked underlying BUY idx=" << i << "\n";
                cancelCycle(cycle_idx);
                return;
            }

            uint64_t oid = oe_.sendNewOrder(
                UNDERLYING_IDS[i], SIDE::BUY, params_.basket_qty,
                static_cast<int32_t>(px.raw()), ORDER_FLAGS::NONE);

            if (oid == 0) {
                std::cerr << "[ARB] sendNewOrder failed for underlying idx=" << i << "\n";
                cancelCycle(cycle_idx);
                return;
            }

            cycle.underlying_bid_ids[i]    = oid;
            cycle.underlying_bid_prices[i] = px;
            cycle.underlying_bids_filled[i] = false;

            order_registry_[oid] = { cycle_idx, OrderRef::Leg::UNDERLYING_BID, i };
        }
    } else {
        // REDEMPTION: buy 1 UNDY at its current best ask
        Price px = etf_bbo_.best_ask;

        if (order_gate_ && !order_gate_(SIDE::BUY, params_.basket_qty, px.raw())) {
            std::cerr << "[ARB] Order gate blocked ETF BUY\n";
            cancelCycle(cycle_idx);
            return;
        }

        uint64_t oid = oe_.sendNewOrder(
            ETF_SYMBOL_ID, SIDE::BUY, params_.basket_qty,
            static_cast<int32_t>(px.raw()), ORDER_FLAGS::NONE);

        if (oid == 0) {
            std::cerr << "[ARB] sendNewOrder failed for ETF\n";
            cancelCycle(cycle_idx);
            return;
        }

        cycle.etf_bid_id    = oid;
        cycle.etf_bid_price = px;
        cycle.etf_bid_filled = false;

        order_registry_[oid] = { cycle_idx, OrderRef::Leg::ETF_BID, 0 };
    }
}

void StrategyArb::handleFill(const OrderRef& ref, BasketCycle& cycle,
                              uint32_t /*filled_qty*/, Price fill_price) {
    const uint32_t idx = ref.cycle_idx;

    switch (ref.leg) {

    case OrderRef::Leg::UNDERLYING_BID:
        cycle.underlying_bid_prices[ref.stock_idx] = fill_price;  // record actual fill
        cycle.underlying_bids_filled[ref.stock_idx] = true;
        std::cout << "[ARB] Cycle #" << idx
                  << " underlying fill stock_idx=" << ref.stock_idx
                  << " @ " << fill_price.raw() << "\n";

        // Check if all 10 underlying bids have filled
        if (allUnderlyingBidsFilled(cycle)) {
            std::cout << "[ARB] Cycle #" << idx << " all underlying bids filled — calling /create\n";
            if (!callEtfService(cycle)) {
                std::cerr << "[ARB] Cycle #" << idx << " /create failed — aborting cycle\n";
                onCycleAbort(idx);
                return;
            }
            if (static_cast<int32_t>(idx) == passive_cycle_idx_)
                passive_cycle_idx_ = -1;
            postExitOrders(idx);
        }
        break;

    case OrderRef::Leg::ETF_BID:
        cycle.etf_bid_price  = fill_price;
        cycle.etf_bid_filled = true;
        std::cout << "[ARB] Cycle #" << idx
                  << " ETF bid filled @ " << fill_price.raw() << "\n";

        std::cout << "[ARB] Cycle #" << idx << " ETF bid filled — calling /redeem\n";
        if (!callEtfService(cycle)) {
            std::cerr << "[ARB] Cycle #" << idx << " /redeem failed — aborting cycle\n";
            onCycleAbort(idx);
            return;
        }
        if (static_cast<int32_t>(idx) == passive_cycle_idx_)
            passive_cycle_idx_ = -1;
        postExitOrders(idx);
        break;

    case OrderRef::Leg::ETF_ASK:
        cycle.etf_ask_price  = fill_price;
        cycle.etf_ask_filled = true;
        std::cout << "[ARB] Cycle #" << idx
                  << " ETF ask filled @ " << fill_price.raw() << "\n";
        checkCycleComplete(idx);
        break;

    case OrderRef::Leg::UNDERLYING_ASK:
        cycle.underlying_ask_prices[ref.stock_idx] = fill_price;
        cycle.underlying_asks_filled[ref.stock_idx] = true;
        std::cout << "[ARB] Cycle #" << idx
                  << " underlying ask fill stock_idx=" << ref.stock_idx
                  << " @ " << fill_price.raw() << "\n";
        checkCycleComplete(idx);
        break;
    }
}

void StrategyArb::postExitOrders(uint32_t cycle_idx) {
    BasketCycle& cycle = active_cycles_[cycle_idx];

    if (cycle.direction == ArbDirection::CREATION) {
        // Sell the newly created UNDY share at current best bid
        Price px = etf_bbo_.best_bid;

        if (order_gate_ && !order_gate_(SIDE::SELL, params_.basket_qty, px.raw())) {
            std::cerr << "[ARB] Order gate blocked ETF SELL\n";
            onCycleAbort(cycle_idx);
            return;
        }

        uint64_t oid = oe_.sendNewOrder(
            ETF_SYMBOL_ID, SIDE::SELL, params_.basket_qty,
            static_cast<int32_t>(px.raw()), ORDER_FLAGS::NONE);

        if (oid == 0) {
            std::cerr << "[ARB] sendNewOrder failed for ETF ask\n";
            onCycleAbort(cycle_idx);
            return;
        }

        cycle.etf_ask_id    = oid;
        cycle.etf_ask_price = px;
        order_registry_[oid] = { cycle_idx, OrderRef::Leg::ETF_ASK, 0 };

    } else {
        // REDEMPTION: sell each of the 10 underlying shares at their current best bid
        for (uint32_t i = 0; i < NUM_UNDERLYING; ++i) {
            Price px = underlying_bbo_[i].best_bid;

            if (order_gate_ && !order_gate_(SIDE::SELL, params_.basket_qty, px.raw())) {
                std::cerr << "[ARB] Order gate blocked underlying SELL idx=" << i << "\n";
                onCycleAbort(cycle_idx);
                return;
            }

            uint64_t oid = oe_.sendNewOrder(
                UNDERLYING_IDS[i], SIDE::SELL, params_.basket_qty,
                static_cast<int32_t>(px.raw()), ORDER_FLAGS::NONE);

            if (oid == 0) {
                std::cerr << "[ARB] sendNewOrder failed for underlying ask idx=" << i << "\n";
                onCycleAbort(cycle_idx);
                return;
            }

            cycle.underlying_ask_ids[i]    = oid;
            cycle.underlying_ask_prices[i] = px;
            cycle.underlying_asks_filled[i] = false;
            order_registry_[oid] = { cycle_idx, OrderRef::Leg::UNDERLYING_ASK, i };
        }
    }
}

// ── Internal: ETF service HTTP calls ─────────────────────────────────────────

bool StrategyArb::callEtfService(BasketCycle& cycle) {
    const char* endpoint = (cycle.direction == ArbDirection::CREATION) ? "create" : "redeem";

    // Build curl command with basic auth and JSON body
    std::ostringstream cmd;
    cmd << "curl -s --max-time 5 "
        << "-u " << params_.team_name << ":" << params_.password << " "
        << "-X POST "
        << params_.etf_service_url << "/" << endpoint << " "
        << "-H \"Content-Type: application/json\" "
        << "-d '{\"amount\":" << params_.basket_qty << "}' "
        << "2>&1";

    FILE* fp = popen(cmd.str().c_str(), "r");
    if (!fp) {
        std::cerr << "[ETF SERVICE] popen failed for /" << endpoint << "\n";
        return false;
    }

    char buf[1024];
    std::string resp;
    while (fgets(buf, sizeof(buf), fp)) resp += buf;
    pclose(fp);

    // Check for "success": true in the response
    if (resp.find("\"success\": true") != std::string::npos ||
        resp.find("\"success\":true")  != std::string::npos) {
        std::cout << "[ETF SERVICE] /" << endpoint << " OK: " << resp << "\n";
        cycle.conversion_called   = true;
        cycle.conversion_complete = true;
        return true;
    }

    std::cerr << "[ETF SERVICE] /" << endpoint << " FAILED: " << resp << "\n";
    return false;
}

// ── Internal: cycle completion / abort ───────────────────────────────────────

void StrategyArb::checkCycleComplete(uint32_t cycle_idx) {
    BasketCycle& cycle = active_cycles_[cycle_idx];

    if (cycle.direction == ArbDirection::CREATION) {
        if (!cycle.etf_ask_filled) return;
    } else {
        bool all = std::all_of(cycle.underlying_asks_filled.begin(),
                               cycle.underlying_asks_filled.end(),
                               [](bool b) { return b; });
        if (!all) return;
    }

    onCycleComplete(cycle_idx);
}

void StrategyArb::onCycleComplete(uint32_t cycle_idx) {
    BasketCycle& cycle = active_cycles_[cycle_idx];
    cycle.complete = true;
    --open_baskets_;

    // ── P&L calculation ───────────────────────────────────────────────────────
    int64_t cost   = 0;
    int64_t revenue = 0;

    if (cycle.direction == ArbDirection::CREATION) {
        for (uint32_t i = 0; i < NUM_UNDERLYING; ++i)
            cost += static_cast<int64_t>(cycle.underlying_bid_prices[i].raw());
        revenue = static_cast<int64_t>(cycle.etf_ask_price.raw());
    } else {
        cost    = static_cast<int64_t>(cycle.etf_bid_price.raw());
        for (uint32_t i = 0; i < NUM_UNDERLYING; ++i)
            revenue += static_cast<int64_t>(cycle.underlying_ask_prices[i].raw());
    }

    int64_t pnl = (revenue - cost) * static_cast<int64_t>(params_.basket_qty);
    std::cout << "[ARB] Cycle #" << cycle_idx << " COMPLETE"
              << " dir=" << (cycle.direction == ArbDirection::CREATION ? "CREATION" : "REDEMPTION")
              << " cost=" << cost
              << " revenue=" << revenue
              << " pnl=" << pnl << "\n";

    // Remove all order_registry_ entries belonging to this cycle
    for (auto it = order_registry_.begin(); it != order_registry_.end(); ) {
        if (it->second.cycle_idx == cycle_idx)
            it = order_registry_.erase(it);
        else
            ++it;
    }
}

void StrategyArb::onCycleAbort(uint32_t cycle_idx) {
    std::cerr << "[ARB] Cycle #" << cycle_idx << " ABORTED\n";
    if (static_cast<int32_t>(cycle_idx) == passive_cycle_idx_)
        passive_cycle_idx_ = -1;
    cancelCycle(cycle_idx);
    if (open_baskets_ > 0) --open_baskets_;
}

void StrategyArb::cancelCycle(uint32_t cycle_idx) {
    if (cycle_idx >= active_cycles_.size()) return;
    BasketCycle& cycle = active_cycles_[cycle_idx];
    if (cycle.complete) return;

    auto tryCancel = [&](uint64_t oid) {
        if (oid == 0) return;
        oe_.sendDeleteOrder(oid);
        order_registry_.erase(oid);
    };

    for (uint32_t i = 0; i < NUM_UNDERLYING; ++i) {
        tryCancel(cycle.underlying_bid_ids[i]);
        tryCancel(cycle.underlying_ask_ids[i]);
    }
    tryCancel(cycle.etf_bid_id);
    tryCancel(cycle.etf_ask_id);

    cycle.complete = true;
}

// ── Internal: stale-order management ─────────────────────────────────────────

void StrategyArb::advanceActiveCycles(uint32_t symbol, const OrderBook& book) {
    int idx = underlyingIndex(symbol);
    if (idx < 0) return;

    auto [bid_qty, bid_price, ask_qty, ask_price] = book.getBestBidAsk();

    for (uint32_t ci = 0; ci < active_cycles_.size(); ++ci) {
        BasketCycle& cycle = active_cycles_[ci];
        if (cycle.complete) continue;

        // Refresh stale exit asks (REDEMPTION: underlying ask not yet filled)
        if (cycle.direction == ArbDirection::REDEMPTION
            && cycle.conversion_complete
            && !cycle.underlying_asks_filled[idx]) {

            uint64_t old_oid = cycle.underlying_ask_ids[idx];
            if (old_oid == 0) continue;

            Price our_price = cycle.underlying_ask_prices[idx];
            int32_t drift   = static_cast<int32_t>(bid_price.raw()) - static_cast<int32_t>(our_price.raw());
            if (std::abs(drift) <= static_cast<int32_t>(params_.stale_ticks * 5)) continue;

            // Cancel old and repost at current best bid
            oe_.sendDeleteOrder(old_oid);
            order_registry_.erase(old_oid);

            uint64_t new_oid = oe_.sendNewOrder(
                UNDERLYING_IDS[idx], SIDE::SELL, params_.basket_qty,
                static_cast<int32_t>(bid_price.raw()), ORDER_FLAGS::NONE);

            if (new_oid) {
                cycle.underlying_ask_ids[idx]    = new_oid;
                cycle.underlying_ask_prices[idx] = bid_price;
                order_registry_[new_oid] = { ci, OrderRef::Leg::UNDERLYING_ASK,
                                             static_cast<uint32_t>(idx) };
            }
        }
    }
}

// ── Internal: helpers ─────────────────────────────────────────────────────────

int StrategyArb::underlyingIndex(uint32_t symbol) const {
    for (uint32_t i = 0; i < NUM_UNDERLYING; ++i)
        if (UNDERLYING_IDS[i] == symbol) return static_cast<int>(i);
    return -1;
}

bool StrategyArb::allBBOsValid() const {
    if (!etf_bbo_.valid) return false;
    for (const auto& bbo : underlying_bbo_)
        if (!bbo.valid) return false;
    return true;
}

bool StrategyArb::allUnderlyingBidsFilled(const BasketCycle& cycle) const {
    return std::all_of(cycle.underlying_bids_filled.begin(),
                       cycle.underlying_bids_filled.end(),
                       [](bool b) { return b; });
}

Price StrategyArb::sumUnderlyingAsks() const {
    int64_t sum = 0;
    for (const auto& bbo : underlying_bbo_) sum += bbo.best_ask.raw();
    return Price(static_cast<int32_t>(sum));
}

Price StrategyArb::sumUnderlyingBids() const {
    int64_t sum = 0;
    for (const auto& bbo : underlying_bbo_) sum += bbo.best_bid.raw();
    return Price(static_cast<int32_t>(sum));
}

// ── Internal: passive bid management ─────────────────────────────────────────

void StrategyArb::managePassiveBids() {
    if (!allBBOsValid()) return;

    int64_t etf_bid    = etf_bbo_.best_bid.raw();
    int64_t basket_bid = sumUnderlyingBids().raw();

    // Bid on the ETF when it is cheaper than the basket; bid on the basket otherwise.
    bool want_etf = (etf_bid < basket_bid);

    if (passive_cycle_idx_ >= 0) {
        if (passive_side_is_etf_ == want_etf) return;  // already on the right side
        cancelPassiveCycle();
    }

    if (open_baskets_ >= params_.max_open_baskets) return;

    BasketCycle cycle;
    cycle.direction = want_etf ? ArbDirection::REDEMPTION : ArbDirection::CREATION;
    active_cycles_.push_back(std::move(cycle));
    uint32_t idx = static_cast<uint32_t>(active_cycles_.size() - 1);
    passive_cycle_idx_   = static_cast<int32_t>(idx);
    passive_side_is_etf_ = want_etf;
    ++open_baskets_;

    std::cout << "[ARB] Passive bid: "
              << (want_etf ? "ETF bid < basket bid — bidding ETF"
                           : "basket bid < ETF bid — bidding basket")
              << " etf_bid=" << etf_bid << " basket_bid=" << basket_bid << "\n";

    postPassiveEntryOrders(idx);
}

void StrategyArb::postPassiveEntryOrders(uint32_t cycle_idx) {
    BasketCycle& cycle = active_cycles_[cycle_idx];

    if (cycle.direction == ArbDirection::REDEMPTION) {
        Price px = etf_bbo_.best_bid;

        if (order_gate_ && !order_gate_(SIDE::BUY, params_.basket_qty, px.raw())) {
            std::cerr << "[ARB] Order gate blocked passive ETF bid\n";
            cancelPassiveCycle();
            return;
        }

        uint64_t oid = oe_.sendNewOrder(
            ETF_SYMBOL_ID, SIDE::BUY, params_.basket_qty,
            static_cast<int32_t>(px.raw()), ORDER_FLAGS::NONE);

        if (oid == 0) {
            std::cerr << "[ARB] sendNewOrder failed for passive ETF bid\n";
            cancelPassiveCycle();
            return;
        }

        cycle.etf_bid_id     = oid;
        cycle.etf_bid_price  = px;
        cycle.etf_bid_filled = false;
        order_registry_[oid] = { cycle_idx, OrderRef::Leg::ETF_BID, 0 };

    } else {
        for (uint32_t i = 0; i < NUM_UNDERLYING; ++i) {
            Price px = underlying_bbo_[i].best_bid;

            if (order_gate_ && !order_gate_(SIDE::BUY, params_.basket_qty, px.raw())) {
                std::cerr << "[ARB] Order gate blocked passive basket bid idx=" << i << "\n";
                cancelPassiveCycle();
                return;
            }

            uint64_t oid = oe_.sendNewOrder(
                UNDERLYING_IDS[i], SIDE::BUY, params_.basket_qty,
                static_cast<int32_t>(px.raw()), ORDER_FLAGS::NONE);

            if (oid == 0) {
                std::cerr << "[ARB] sendNewOrder failed for passive basket bid idx=" << i << "\n";
                cancelPassiveCycle();
                return;
            }

            cycle.underlying_bid_ids[i]     = oid;
            cycle.underlying_bid_prices[i]  = px;
            cycle.underlying_bids_filled[i] = false;
            order_registry_[oid] = { cycle_idx, OrderRef::Leg::UNDERLYING_BID, i };
        }
    }
}

void StrategyArb::cancelPassiveCycle() {
    if (passive_cycle_idx_ < 0) return;
    uint32_t idx       = static_cast<uint32_t>(passive_cycle_idx_);
    passive_cycle_idx_ = -1;
    cancelCycle(idx);
    if (open_baskets_ > 0) --open_baskets_;
}