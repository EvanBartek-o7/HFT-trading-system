#include <iostream>
#include <cstring>
#include <functional>
#include <vector>

#include "orderBook.hpp"
#include "../mcast_parser/mcast_parser.hpp"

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

    for (const auto& r : test_results) {
        if (r.passed) passed++;
        else {
            failed++;
            std::cout << "FAILED: " << r.name << " (" << r.message << ")\n";
        }
    }

    std::cout << "\nPassed: " << passed << "/" << test_results.size() << "\n";
    std::cout << "Failed: " << failed << "/" << test_results.size() << "\n";
}

// ============================================================================
// Helper
// ============================================================================

int dispatch_to_orderbook(OrderBook& book, mcast_parser& parser) {
    switch (parser.get_msg_type()) {
        case MSG_TYPE::NEW_ORDER:
            return book.handleNewOrder(parser.new_order_msg);
        case MSG_TYPE::DELETE_ORDER:
            return book.handleDeleteOrder(parser.delete_order_msg);
        case MSG_TYPE::MODIFY_ORDER:
            return book.handleModifyOrder(parser.modify_order_msg);
        case MSG_TYPE::TRADE:
            return book.handleTrade(parser.trade_msg);
        default:
            return OB_ERR_UNKNOWN_MSG_TYPE;
    }
}

// ============================================================================
// Tests
// ============================================================================

bool test_parse_and_add_single_order() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    const unsigned char raw_buffer[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x01,0x4d,0x76,0x07,
        0x40,0xbb,0x79,0x2f,0x03,0x36,0x05,0x00,
        0x01,
        0x61,0xb5,0x79,0x2f,0x03,0x36,0x05,0x00,
        0x01,
        0x00,0x00,0x00,0x02,
        0x3c,0x00,0x00,0x00,
        0xca,0x08,0x00,0x00,0x00
    };

    parser.parse_dgram((const char*)raw_buffer, sizeof(raw_buffer));

    if (dispatch_to_orderbook(book, parser) != 0) return false;

    return book.orderIdToOrderMap.size() == 1
        && book.priceToPLOMap.size() == 1;
}

bool test_parse_multiple_orders_sequence() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    const unsigned char buffer1[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x01,0x00,0x00,0x00,
        0,0,0,0,0,0,0,0,
        0x01,
        0x01,0,0,0,0,0,0,0,
        0x3c,0,0,0,
        0x0a,0,0,0,
        0x01
    };

    parser.parse_dgram((const char*)buffer1, sizeof(buffer1));
    if (dispatch_to_orderbook(book, parser) != 0) return false;

    const unsigned char buffer2[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x02,0x00,0x00,0x00,
        0,0,0,0,0,0,0,0,
        0x01,
        0x02,0,0,0,0,0,0,0,
        0x41,0,0,0,
        0x14,0,0,0,
        0x02
    };

    parser.parse_dgram((const char*)buffer2, sizeof(buffer2));
    if (dispatch_to_orderbook(book, parser) != 0) return false;

    auto bid = book.getBestBid();
    auto ask = book.getBestAsk();

    return book.orderIdToOrderMap.size() == 2
        && bid && ask
        && bid->price == 60
        && ask->price == 65
        && book.getSpread() == 5;
}

bool test_parse_order_then_delete() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    const unsigned char add[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x01,0,0,0,
        0,0,0,0,0,0,0,0,
        0x01,
        0x01,0,0,0,0,0,0,0,
        0x64,0,0,0,
        0x32,0,0,0,
        0x01
    };

    parser.parse_dgram((const char*)add, sizeof(add));
    if (dispatch_to_orderbook(book, parser) != 0) return false;

    const unsigned char del[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x02,0,0,0,
        0,0,0,0,0,0,0,0,
        0x02,
        0x01,0,0,0,0,0,0,0
    };

    parser.parse_dgram((const char*)del, sizeof(del));
    if (dispatch_to_orderbook(book, parser) != 0) return false;

    return book.orderIdToOrderMap.empty()
        && book.priceToPLOMap.empty();
}

bool test_parse_order_then_trade() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    const unsigned char add[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x01,0,0,0,
        0,0,0,0,0,0,0,0,
        0x01,
        0x01,0,0,0,0,0,0,0,
        0x64,0,0,0,
        0x32,0,0,0,
        0x01
    };

    parser.parse_dgram((const char*)add, sizeof(add));
    if (dispatch_to_orderbook(book, parser) != 0) return false;

    const unsigned char trade[] = {
        0x47,0x4f,0x49,0x52,0x49,0x53,0x48,0x21,
        0x2d,0x00,
        0x02,0,0,0,
        0,0,0,0,0,0,0,0,
        0x04,
        0x01,0,0,0,0,0,0,0,
        0x64,0,0,0,
        0x14,0,0,0,
        0x01
    };

    parser.parse_dgram((const char*)trade, sizeof(trade));
    if (dispatch_to_orderbook(book, parser) != 0) return false;

    return book.orderIdToOrderMap[1].quantity == 30;
}

// ============================================================================
// Main
// ============================================================================

int main() {
    std::cout << "OrderBook Integration Tests\n\n";

    RUN_TEST(test_parse_and_add_single_order);
    RUN_TEST(test_parse_multiple_orders_sequence);
    RUN_TEST(test_parse_order_then_delete);
    RUN_TEST(test_parse_order_then_trade);

    print_summary();

    for (auto& r : test_results)
        if (!r.passed) return 1;

    return 0;
}
