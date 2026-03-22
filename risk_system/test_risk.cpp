/**
 * test_risk.cpp — unit + integration tests for the risk system components
 *
 * Part 1 (no network required): PositionTracker, PNLTracker, ExposureTracker with no orders
 * Part 2 (requires exchange):   ExposureTracker with live orders, RiskSystem callback wiring
 *
 * Build (from risk_system/):
 *   clang++ -std=c++17 -Wall -Wextra \
 *     -I ../classes/include \
 *     -I include \
 *     -I ../orderEntry \
 *     -I ../strategy/include \
 *     ../classes/src/orderBook.cpp \
 *     ../classes/src/plo.cpp \
 *     ../classes/src/dgram.cpp \
 *     ../orderEntry/oe_client.cpp \
 *     src/update_position.cpp \
 *     src/track_PNL.cpp \
 *     src/track_exposure.cpp \
 *     src/risk_system.cpp \
 *     ../strategy/src/strategy.cpp \
 *     test_risk.cpp -o test_risk
 *
 * Run:
 *   ./test_risk           — Part 1 only
 *   ./test_risk --live    — Part 1 + Part 2 (exchange must be reachable)
 */

#include <iostream>
#include <cassert>
#include <string>
#include <cstring>

#include "update_position.hpp"
#include "track_PNL.hpp"
#include "track_exposure.hpp"
#include "risk_system.hpp"
#include "strategy.hpp"

// ─── helpers ──────────────────────────────────────────────────────────────────

static int tests_run    = 0;
static int tests_passed = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        ++tests_run;                                                       \
        if (cond) {                                                        \
            ++tests_passed;                                                \
            std::cout << "  PASS  " #cond "\n";                           \
        } else {                                                           \
            std::cout << "  FAIL  " #cond                                 \
                      << "  (" << __FILE__ << ":" << __LINE__ << ")\n";   \
        }                                                                  \
    } while (0)

static void section(const char* name) {
    std::cout << "\n=== " << name << " ===\n";
}

// ─── Part 1a: PositionTracker ─────────────────────────────────────────────────

static void test_position_tracker() {
    section("PositionTracker");

    PositionTracker pos;
    CHECK(pos.getPosition().raw()       == 0);
    CHECK(pos.getTotalQtyBought().raw() == 0);
    CHECK(pos.getTotalQtySold().raw()   == 0);

    // BUY 10
    pos.update_position(SIDE::BUY, Quantity{10});
    CHECK(pos.getPosition().raw()       == 10);
    CHECK(pos.getTotalQtyBought().raw() == 10);
    CHECK(pos.getTotalQtySold().raw()   == 0);

    // SELL 4
    pos.update_position(SIDE::SELL, Quantity{4});
    CHECK(pos.getPosition().raw()       == 6);
    CHECK(pos.getTotalQtyBought().raw() == 10);
    CHECK(pos.getTotalQtySold().raw()   == 4);

    // BUY 2 more
    pos.update_position(SIDE::BUY, Quantity{2});
    CHECK(pos.getPosition().raw()       == 8);
    CHECK(pos.getTotalQtyBought().raw() == 12);

    // SELL all — go flat
    pos.update_position(SIDE::SELL, Quantity{8});
    CHECK(pos.getPosition().raw()       == 0);
    CHECK(pos.getTotalQtyBought().raw() == 12);
    CHECK(pos.getTotalQtySold().raw()   == 12);
}

// ─── Part 1b: PNLTracker ──────────────────────────────────────────────────────

static void test_pnl_tracker() {
    section("PNLTracker — basic realized PNL");

    PositionTracker pos;
    PNLTracker pnl(pos);

    CHECK(pnl.get_realized_pnl()   == 0);
    CHECK(pnl.get_unrealized_pnl() == 0);
    CHECK(pnl.get_total_pnl()      == 0);

    // Buy 5 @ 100 — spent 500, sold nothing → realized = -500
    pos.update_position(SIDE::BUY, Quantity{5});
    pnl.on_fill(SIDE::BUY, 5, 100);
    CHECK(pnl.get_realized_pnl() == -500);

    // Sell 5 @ 105 — received 525 → realized = 525 - 500 = 25
    pos.update_position(SIDE::SELL, Quantity{5});
    pnl.on_fill(SIDE::SELL, 5, 105);
    CHECK(pnl.get_realized_pnl() == 25);

    // Position is flat again → unrealized = 0 regardless of mark
    pnl.update_mark_price(200);
    CHECK(pnl.get_unrealized_pnl() == 0);
    CHECK(pnl.get_total_pnl()      == 25);
}

static void test_pnl_mark_to_market() {
    section("PNLTracker — mark-to-market (unrealized PNL)");

    PositionTracker pos;
    PNLTracker pnl(pos);

    // Buy 10 @ 100, hold the position
    pos.update_position(SIDE::BUY, Quantity{10});
    pnl.on_fill(SIDE::BUY, 10, 100);
    CHECK(pnl.get_realized_pnl() == -1000);

    // Mark at 102 → unrealized = 10 * 102 = 1020, total = -1000 + 1020 = 20
    pnl.update_mark_price(102);
    CHECK(pnl.get_unrealized_pnl() == 1020);
    CHECK(pnl.get_total_pnl()      == 20);

    // Mark at 98 → unrealized = 10 * 98 = 980, total = -20 (loss)
    pnl.update_mark_price(98);
    CHECK(pnl.get_unrealized_pnl() == 980);
    CHECK(pnl.get_total_pnl()      == -20);
}

static void test_pnl_partial_sell() {
    section("PNLTracker — partial sells");

    PositionTracker pos;
    PNLTracker pnl(pos);

    // Buy 10 @ 100
    pos.update_position(SIDE::BUY, Quantity{10});
    pnl.on_fill(SIDE::BUY, 10, 100);

    // Sell 5 @ 110
    pos.update_position(SIDE::SELL, Quantity{5});
    pnl.on_fill(SIDE::SELL, 5, 110);

    // realized = 550 - 1000 = -450, position = 5
    CHECK(pnl.get_realized_pnl() == -450);

    // Mark at 112 → unrealized = 5 * 112 = 560, total = 110
    pnl.update_mark_price(112);
    CHECK(pnl.get_unrealized_pnl() == 560);
    CHECK(pnl.get_total_pnl()      == 110);
}

// ─── Part 1c: ExposureTracker with no orders ─────────────────────────────────

static void test_exposure_no_orders() {
    section("ExposureTracker — flat position, no orders");

    PositionTracker pos;
    OrderEntryClient oe;   // not connected — orders map is empty
    ExposureTracker exp(oe, pos);

    CHECK(exp.get_outstanding_buy_qty()  == 0);
    CHECK(exp.get_outstanding_sell_qty() == 0);
    CHECK(exp.get_buy_exposure()         == 0);
    CHECK(exp.get_sell_exposure()        == 0);

    // With a long position of 5, sell exposure increases even with no orders
    pos.update_position(SIDE::BUY, Quantity{5});
    CHECK(exp.get_buy_exposure()  == 5);   // position + 0 outstanding buys
    CHECK(exp.get_sell_exposure() == -5);  // -position + 0 outstanding sells
                                           // (negative means net long, not exposed to sells)
}

// ─── Part 2: live exchange tests ──────────────────────────────────────────────

static void test_exposure_live(OrderEntryClient& oe) {
    section("ExposureTracker — live orders (exchange connected)");

    PositionTracker pos;
    ExposureTracker exp(oe, pos);

    // Baseline — should reflect any pre-existing orders
    int64_t buy_before = exp.get_buy_exposure();
    std::cout << "  buy_exposure before order:  " << buy_before  << "\n";
    std::cout << "  sell_exposure before order: " << exp.get_sell_exposure() << "\n";

    // Send a BUY order and check exposure increases
    uint64_t oid = oe.sendNewOrder(1, SIDE::BUY, 10, 50);  // low price, unlikely to fill
    if (oid == 0) {
        std::cout << "  SKIP  sendNewOrder failed (exchange may have rejected)\n";
        return;
    }
    std::cout << "  Sent BUY 10 @ 50, order_id=" << oid << "\n";
    oe.drainResponses(500);

    ++tests_run;
    int64_t buy_after = exp.get_buy_exposure();
    std::cout << "  buy_exposure after order:   " << buy_after << "\n";
    if (buy_after == buy_before + 10) {
        ++tests_passed;
        std::cout << "  PASS  buy_exposure increased by 10\n";
    } else {
        std::cout << "  FAIL  expected buy_exposure=" << (buy_before + 10)
                  << " got=" << buy_after << "\n";
    }

    // Cancel the order and check exposure drops back
    oe.sendDeleteOrder(oid);
    oe.drainResponses(500);

    ++tests_run;
    int64_t buy_cancelled = exp.get_buy_exposure();
    std::cout << "  buy_exposure after cancel:  " << buy_cancelled << "\n";
    if (buy_cancelled == buy_before) {
        ++tests_passed;
        std::cout << "  PASS  buy_exposure returned to baseline\n";
    } else {
        std::cout << "  FAIL  expected=" << buy_before << " got=" << buy_cancelled << "\n";
    }
}

static void test_risk_callbacks(OrderEntryClient& oe) {
    section("RiskSystem — wire_callbacks() updates position and PNL on fill");

    PositionTracker pos;
    Strategy        strat(pos, oe);
    RiskSystem      risk(strat, oe, pos);
    risk.wire_callbacks();

    std::cout << "  position before fill: " << pos.getPosition() << "\n";
    std::cout << "  total_pnl before fill: " << risk.get_pnl_tracker().get_total_pnl() << "\n";

    // Send a BUY at market (use a high price to maximise chance of fill)
    // NOTE: whether this actually fills depends on the live book
    risk.get_pnl_tracker().update_mark_price(10000);  // set mark so unrealized is visible

    uint64_t oid = oe.sendNewOrder(1, SIDE::BUY, 1, 999999);
    if (oid == 0) {
        std::cout << "  SKIP  sendNewOrder failed\n";
        return;
    }
    std::cout << "  Sent aggressive BUY 1 @ 999999, order_id=" << oid << "\n";
    oe.drainResponses(2000);

    std::cout << "  position after responses: " << pos.getPosition() << "\n";
    std::cout << "  total_pnl after responses: " << risk.get_pnl_tracker().get_total_pnl() << "\n";
    std::cout << "  (verify above values changed if a fill was received)\n";

    // Clean up any remaining live order
    risk.cancel_all_orders();
    oe.drainResponses(500);
}

// ─── main ─────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    bool run_live = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--live") == 0)
            run_live = true;

    std::cout << "=== Risk System Tests ===\n";
    if (!run_live)
        std::cout << "(Pass --live to also run exchange-connected tests)\n";

    // Part 1 — no network needed
    test_position_tracker();
    test_pnl_tracker();
    test_pnl_mark_to_market();
    test_pnl_partial_sell();
    test_exposure_no_orders();

    // Part 2 — requires live exchange
    if (run_live) {
        OrderEntryClient oe;
        oe.callbacks.on_ack = [](const order_ack& m) {
            std::cout << "  [ACK]    order_id=" << m.order_id << "\n";
        };
        oe.callbacks.on_reject = [](const order_reject& m) {
            std::cout << "  [REJECT] order_id=" << m.order_id
                      << " reason=" << static_cast<int>(m.reject_reason) << "\n";
        };
        oe.callbacks.on_fill = [](const order_fill& m) {
            std::cout << "  [FILL]   order_id=" << m.order_id
                      << " qty=" << m.quantity << " price=" << m.price << "\n";
        };
        oe.callbacks.on_closed = [](const order_closed& m) {
            std::cout << "  [CLOSED] order_id=" << m.order_id << "\n";
        };

        std::cout << "\n=== Connecting to exchange ===\n";
        if (!oe.connect()) {
            std::cerr << "Failed to connect — skipping live tests\n";
        } else {
            std::cout << "Connected. session_id=" << oe.sessionId() << "\n";
            test_exposure_live(oe);
            test_risk_callbacks(oe);
            oe.disconnect();
        }
    }

    // Summary
    std::cout << "\n=== Results: " << tests_passed << "/" << tests_run << " passed ===\n";
    return (tests_passed == tests_run) ? 0 : 1;
}
