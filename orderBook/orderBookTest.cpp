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
    std::cout << "\n========================================\n";
    std::cout << "            TEST SUMMARY                \n";
    std::cout << "========================================\n";

    int passed = 0;
    int failed = 0;

    for (const auto& result : test_results) {
        if (result.passed) passed++;
        else {
            failed++;
            std::cout << "  FAILED: " << result.name
                      << " (" << result.message << ")\n";
        }
    }

    std::cout << "\n  Passed: " << passed << "/" << test_results.size() << "\n";
    std::cout << "  Failed: " << failed << "/" << test_results.size() << "\n";
    std::cout << "========================================\n";
}

// ============================================================================
// Helpers — build real message structs
// ============================================================================

new_order make_new(uint64_t id, int32_t price, uint32_t qty, SIDE side)
{
    new_order m{};
    m.order_id = id;
    m.price = price;
    m.quantity = qty;
    m.side = side;
    return m;
}

delete_order make_delete(uint64_t id)
{
    delete_order m{};
    m.order_id = id;
    return m;
}

modify_order make_modify(uint64_t id, int32_t price, uint32_t qty)
{
    modify_order m{};
    m.order_id = id;
    m.price = price;
    m.quantity = qty;
    return m;
}

trade make_trade(uint64_t id, int32_t price, uint32_t qty, SIDE side)
{
    trade m{};
    m.order_id = id;
    m.price = price;
    m.quantity = qty;
    return m;
}

// ============================================================================
// Tests
// ============================================================================

bool test_empty_book() {
    OrderBook book;

    if (book.getBestBid() != nullptr) return false;
    if (book.getBestAsk() != nullptr) return false;
    if (book.getSpread() != -1) return false;

    return true;
}

bool test_add_single_bid() {
    OrderBook book;

    auto msg = make_new(1001, 100, 50, SIDE::BUY);

    if (book.handleNewOrder(msg) != OB_SUCCESS) return false;

    auto* best = book.getBestBid();
    if (!best) return false;
    if (best->price != 100) return false;
    if (best->total_qty != 50) return false;

    return true;
}

bool test_add_single_ask() {
    OrderBook book;

    auto msg = make_new(1001, 105, 30, SIDE::SELL);

    if (book.handleNewOrder(msg) != OB_SUCCESS) return false;

    auto* best = book.getBestAsk();
    if (!best) return false;
    if (best->price != 105) return false;
    if (best->total_qty != 30) return false;

    return true;
}

bool test_spread() {
    OrderBook book;

    auto bid = make_new(1, 100, 50, SIDE::BUY);
    auto ask = make_new(2, 105, 50, SIDE::SELL);

    book.handleNewOrder(bid);
    book.handleNewOrder(ask);

    return book.getSpread() == 5;
}

bool test_delete() {
    OrderBook book;

    auto add = make_new(1, 100, 50, SIDE::BUY);
    book.handleNewOrder(add);

    auto del = make_delete(1);

    if (book.handleDeleteOrder(del) != OB_SUCCESS) return false;

    return book.getBestBid() == nullptr;
}

bool test_trade_full_fill() {
    OrderBook book;

    auto add = make_new(1, 100, 50, SIDE::BUY);
    book.handleNewOrder(add);

    auto t = make_trade(1, 100, 50, SIDE::BUY);

    if (book.handleTrade(t) != OB_SUCCESS) return false;

    return book.getBestBid() == nullptr;
}

// ============================================================================
// Main
// ============================================================================

int main() {
    std::cout << "========================================\n";
    std::cout << "       OrderBook Unit Tests             \n";
    std::cout << "========================================\n\n";

    RUN_TEST(test_empty_book);
    RUN_TEST(test_add_single_bid);
    RUN_TEST(test_add_single_ask);
    RUN_TEST(test_spread);
    RUN_TEST(test_delete);
    RUN_TEST(test_trade_full_fill);

    print_summary();

    for (auto& r : test_results)
        if (!r.passed) return 1;

    return 0;
}
