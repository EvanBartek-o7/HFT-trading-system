#include <iostream>
#include <cstring>
#include <functional>
#include <vector>

#include "orderBook.hpp"

// ============================================================================
// Test Framework
// ============================================================================

struct TestResult {
    std::string name;
    bool passed;
    std::string message;
};

static std::vector<TestResult> test_results;

#define RUN_TEST(test_func) run_test(#test_func, test_func)

void run_test(const std::string& name, std::function<bool()> test_func) {
    std::cout << "Running: " << name << "... ";
    try {
        bool passed = test_func();
        test_results.push_back({name, passed, passed ? "OK" : "FAILED"});
        std::cout << (passed ? "PASSED" : "FAILED") << std::endl;
    } catch (const std::exception& e) {
        test_results.push_back({name, false, std::string("EXCEPTION: ") + e.what()});
        std::cout << "EXCEPTION: " << e.what() << std::endl;
    }
}

void print_summary() {
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "            TEST SUMMARY                " << std::endl;
    std::cout << "========================================" << std::endl;

    int passed = 0;
    int failed = 0;

    for (const auto& result : test_results) {
        if (result.passed) {
            passed++;
        } else {
            failed++;
            std::cout << "  FAILED: " << result.name << " (" << result.message << ")" << std::endl;
        }
    }

    std::cout << std::endl;
    std::cout << "  Passed: " << passed << "/" << test_results.size() << std::endl;
    std::cout << "  Failed: " << failed << "/" << test_results.size() << std::endl;
    std::cout << "========================================" << std::endl;
}

// ============================================================================
// Helper Functions
// ============================================================================

DGram make_dgram(MSG_TYPE type, uint64_t order_id, int32_t price, uint32_t qty, SIDE side) {
    DGram d;
    std::memset(&d, 0, sizeof(DGram));
    d.header.msg_type = type;
    d.order_id = order_id;
    d.price = price;
    d.quantity = qty;
    d.aggressor_side = side;
    return d;
}

// ============================================================================
// Tests
// ============================================================================

bool test_empty_book() {
    OrderBook book;

    if (book.getBestBid() != nullptr) return false;
    if (book.getBestAsk() != nullptr) return false;
    if (book.getSpread() != -1) return false;
    if (!book.orderIdToOrderMap.empty()) return false;
    if (!book.priceToPLOMap.empty()) return false;

    return true;
}

bool test_add_single_bid() {
    OrderBook book;

    DGram d = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    int result = book.handleDGram(d);

    if (result != 0) return false;
    if (book.orderIdToOrderMap.size() != 1) return false;
    if (book.priceToPLOMap.size() != 1) return false;

    PriceLevel* best = book.getBestBid();
    if (best == nullptr) return false;
    if (best->price != 100) return false;
    if (best->total_qty != 50) return false;
    if (best->num_orders != 1) return false;
    if (best->is_bid != true) return false;

    if (book.getBestAsk() != nullptr) return false;

    return true;
}

bool test_add_single_ask() {
    OrderBook book;

    DGram d = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 105, 30, SIDE::SELL);
    int result = book.handleDGram(d);

    if (result != 0) return false;

    PriceLevel* best = book.getBestAsk();
    if (best == nullptr) return false;
    if (best->price != 105) return false;
    if (best->total_qty != 30) return false;
    if (best->is_bid != false) return false;

    if (book.getBestBid() != nullptr) return false;

    return true;
}

bool test_multiple_bids_same_price() {
    OrderBook book;

    DGram d1 = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    DGram d2 = make_dgram(MSG_TYPE::NEW_ORDER, 1002, 100, 30, SIDE::BUY);
    DGram d3 = make_dgram(MSG_TYPE::NEW_ORDER, 1003, 100, 20, SIDE::BUY);

    if (book.handleDGram(d1) != 0) return false;
    if (book.handleDGram(d2) != 0) return false;
    if (book.handleDGram(d3) != 0) return false;

    if (book.orderIdToOrderMap.size() != 3) return false;
    if (book.priceToPLOMap.size() != 1) return false;

    PriceLevel* best = book.getBestBid();
    if (best == nullptr) return false;
    if (best->price != 100) return false;
    if (best->total_qty != 100) return false;
    if (best->num_orders != 3) return false;

    return true;
}

bool test_multiple_bids_different_prices() {
    OrderBook book;

    DGram d1 = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    DGram d2 = make_dgram(MSG_TYPE::NEW_ORDER, 1002, 102, 30, SIDE::BUY);
    DGram d3 = make_dgram(MSG_TYPE::NEW_ORDER, 1003, 99, 20, SIDE::BUY);

    if (book.handleDGram(d1) != 0) return false;
    if (book.handleDGram(d2) != 0) return false;
    if (book.handleDGram(d3) != 0) return false;

    if (book.priceToPLOMap.size() != 3) return false;

    PriceLevel* best = book.getBestBid();
    if (best == nullptr) return false;
    if (best->price != 102) return false;
    if (best->total_qty != 30) return false;

    return true;
}

bool test_multiple_asks_different_prices() {
    OrderBook book;

    DGram d1 = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 105, 50, SIDE::SELL);
    DGram d2 = make_dgram(MSG_TYPE::NEW_ORDER, 1002, 103, 30, SIDE::SELL);
    DGram d3 = make_dgram(MSG_TYPE::NEW_ORDER, 1003, 110, 20, SIDE::SELL);

    if (book.handleDGram(d1) != 0) return false;
    if (book.handleDGram(d2) != 0) return false;
    if (book.handleDGram(d3) != 0) return false;

    PriceLevel* best = book.getBestAsk();
    if (best == nullptr) return false;
    if (best->price != 103) return false;
    if (best->total_qty != 30) return false;

    return true;
}

bool test_spread_calculation() {
    OrderBook book;

    DGram bid = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    DGram ask = make_dgram(MSG_TYPE::NEW_ORDER, 1002, 105, 30, SIDE::SELL);

    if (book.handleDGram(bid) != 0) return false;
    if (book.handleDGram(ask) != 0) return false;

    if (book.getSpread() != 5) return false;

    return true;
}

bool test_delete_single_order() {
    OrderBook book;

    DGram add = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    if (book.handleDGram(add) != 0) return false;

    DGram del = make_dgram(MSG_TYPE::DELETE_ORDER, 1001, 0, 0, SIDE::BUY);
    if (book.handleDGram(del) != 0) return false;

    if (!book.orderIdToOrderMap.empty()) return false;
    if (!book.priceToPLOMap.empty()) return false;
    if (book.getBestBid() != nullptr) return false;

    return true;
}

bool test_delete_one_of_many() {
    OrderBook book;

    DGram d1 = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    DGram d2 = make_dgram(MSG_TYPE::NEW_ORDER, 1002, 100, 30, SIDE::BUY);

    if (book.handleDGram(d1) != 0) return false;
    if (book.handleDGram(d2) != 0) return false;

    DGram del = make_dgram(MSG_TYPE::DELETE_ORDER, 1001, 0, 0, SIDE::BUY);
    if (book.handleDGram(del) != 0) return false;

    if (book.orderIdToOrderMap.size() != 1) return false;
    if (book.priceToPLOMap.size() != 1) return false;

    PriceLevel* best = book.getBestBid();
    if (best == nullptr) return false;
    if (best->total_qty != 30) return false;
    if (best->num_orders != 1) return false;

    return true;
}

bool test_delete_nonexistent_order() {
    OrderBook book;

    DGram del = make_dgram(MSG_TYPE::DELETE_ORDER, 9999, 0, 0, SIDE::BUY);
    int result = book.handleDGram(del);

    if (result != 1) return false;

    return true;
}

bool test_modify_increase_qty() {
    OrderBook book;

    DGram add = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    if (book.handleDGram(add) != 0) return false;

    DGram mod = make_dgram(MSG_TYPE::MODIFY_ORDER, 1001, 100, 80, SIDE::BUY);
    if (book.handleDGram(mod) != 0) return false;

    if (book.orderIdToOrderMap[1001].quantity != 80) return false;
    if (book.getBestBid()->total_qty != 80) return false;

    return true;
}

bool test_modify_decrease_qty() {
    OrderBook book;

    DGram add = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    if (book.handleDGram(add) != 0) return false;

    DGram mod = make_dgram(MSG_TYPE::MODIFY_ORDER, 1001, 100, 20, SIDE::BUY);
    if (book.handleDGram(mod) != 0) return false;

    if (book.orderIdToOrderMap[1001].quantity != 20) return false;
    if (book.getBestBid()->total_qty != 20) return false;

    return true;
}

bool test_trade_partial_fill() {
    OrderBook book;

    DGram add = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    if (book.handleDGram(add) != 0) return false;

    DGram trade = make_dgram(MSG_TYPE::TRADE, 1001, 100, 20, SIDE::BUY);
    if (book.handleDGram(trade) != 0) return false;

    if (book.orderIdToOrderMap.size() != 1) return false;
    if (book.orderIdToOrderMap[1001].quantity != 30) return false;
    if (book.getBestBid()->total_qty != 30) return false;

    return true;
}

bool test_trade_full_fill() {
    OrderBook book;

    DGram add = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    if (book.handleDGram(add) != 0) return false;

    DGram trade = make_dgram(MSG_TYPE::TRADE, 1001, 100, 50, SIDE::BUY);
    if (book.handleDGram(trade) != 0) return false;

    if (!book.orderIdToOrderMap.empty()) return false;
    if (!book.priceToPLOMap.empty()) return false;
    if (book.getBestBid() != nullptr) return false;

    return true;
}

bool test_duplicate_order_id() {
    OrderBook book;

    DGram d1 = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 100, 50, SIDE::BUY);
    DGram d2 = make_dgram(MSG_TYPE::NEW_ORDER, 1001, 105, 30, SIDE::BUY);

    if (book.handleDGram(d1) != 0) return false;
    if (book.handleDGram(d2) != 1) return false;

    if (book.orderIdToOrderMap.size() != 1) return false;
    if (book.orderIdToOrderMap[1001].price != 100) return false;

    return true;
}

bool test_heartbeat_ignored() {
    OrderBook book;

    DGram hb;
    std::memset(&hb, 0, sizeof(DGram));
    hb.header.msg_type = MSG_TYPE::HEARTBEAT;

    if (book.handleDGram(hb) != 0) return false;
    if (!book.orderIdToOrderMap.empty()) return false;

    return true;
}

// ============================================================================
// Main
// ============================================================================

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "       OrderBook Unit Tests             " << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;

    // Basic tests
    RUN_TEST(test_empty_book);
    RUN_TEST(test_add_single_bid);
    RUN_TEST(test_add_single_ask);

    // Multiple orders tests
    RUN_TEST(test_multiple_bids_same_price);
    RUN_TEST(test_multiple_bids_different_prices);
    RUN_TEST(test_multiple_asks_different_prices);
    RUN_TEST(test_spread_calculation);

    // Delete tests
    RUN_TEST(test_delete_single_order);
    RUN_TEST(test_delete_one_of_many);
    RUN_TEST(test_delete_nonexistent_order);

    // Modify tests
    RUN_TEST(test_modify_increase_qty);
    RUN_TEST(test_modify_decrease_qty);

    // Trade tests
    RUN_TEST(test_trade_partial_fill);
    RUN_TEST(test_trade_full_fill);

    // Edge cases
    RUN_TEST(test_duplicate_order_id);
    RUN_TEST(test_heartbeat_ignored);

    print_summary();

    for (const auto& result : test_results) {
        if (!result.passed) return 1;
    }

    return 0;
}