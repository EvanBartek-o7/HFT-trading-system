#include <iostream>
#include <cstring>
#include <functional>
#include <vector>

#include "orderBook.hpp"
#include "mcast_parser.hpp"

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

std::string msg_type_to_string(MSG_TYPE type) {
    switch (type) {
        case MSG_TYPE::HEARTBEAT:     return "HEARTBEAT";
        case MSG_TYPE::NEW_ORDER:     return "NEW_ORDER";
        case MSG_TYPE::DELETE_ORDER:  return "DELETE_ORDER";
        case MSG_TYPE::MODIFY_ORDER:  return "MODIFY_ORDER";
        case MSG_TYPE::TRADE:         return "TRADE";
        case MSG_TYPE::TRADE_SUMMARY: return "TRADE_SUMMARY";
        case MSG_TYPE::SNAPSHOT_INFO: return "SNAPSHOT_INFO";
        default:                      return "UNKNOWN";
    }
}

std::string side_to_string(SIDE side) {
    switch (side) {
        case SIDE::BUY:  return "BUY";
        case SIDE::SELL: return "SELL";
        default:         return "UNKNOWN";
    }
}

void print_dgram(const DGram& d) {
    std::cout << "    === DGram ===" << std::endl;
    std::cout << "      Msg Type:  " << msg_type_to_string(d.header.msg_type) << std::endl;
    std::cout << "      Order ID:  " << d.order_id << std::endl;
    std::cout << "      Price:     " << d.price << std::endl;
    std::cout << "      Quantity:  " << d.quantity << std::endl;
    std::cout << "      Side:      " << side_to_string(d.aggressor_side) << std::endl;
}

// ============================================================================
// Integration Tests
// ============================================================================

bool test_parse_and_add_single_order() {
    mcast_parser parser("239.0.0.1", 0);

    const unsigned char raw_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x01, 0x4d, 0x76, 0x07,
        0x40, 0xbb, 0x79, 0x2f, 0x03, 0x36, 0x05, 0x00,
        0x01,
        0x61, 0xb5, 0x79, 0x2f, 0x03, 0x36, 0x05, 0x00,
        0x01,
        0x00, 0x00, 0x00, 0x02,
        0x3c, 0x00, 0x00, 0x00,
        0xca, 0x08, 0x00, 0x00, 0x00
    };

    parser.parse_dgram(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));
    const DGram& out = parser.output_dgram;

    OrderBook book;
    int result = book.handleDGram(out);

    if (result != 0) return false;
    if (book.orderIdToOrderMap.size() != 1) return false;
    if (book.priceToPLOMap.size() != 1) return false;

    return true;
}

bool test_parse_multiple_orders_sequence() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    // First order: BUY at price 60
    const unsigned char buffer1[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x01, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,  // NEW_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x3c, 0x00, 0x00, 0x00,  // price = 60
        0x0a, 0x00, 0x00, 0x00,  // quantity = 10
        0x01  // BUY
    };

    parser.parse_dgram(reinterpret_cast<const char*>(buffer1), sizeof(buffer1));
    if (book.handleDGram(parser.output_dgram) != 0) return false;

    // Second order: SELL at price 65
    const unsigned char buffer2[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x02, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,  // NEW_ORDER
        0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 2
        0x41, 0x00, 0x00, 0x00,  // price = 65
        0x14, 0x00, 0x00, 0x00,  // quantity = 20
        0x02  // SELL
    };

    parser.parse_dgram(reinterpret_cast<const char*>(buffer2), sizeof(buffer2));
    if (book.handleDGram(parser.output_dgram) != 0) return false;

    // Verify state
    if (book.orderIdToOrderMap.size() != 2) return false;
    if (book.priceToPLOMap.size() != 2) return false;

    PriceLevel* bestBid = book.getBestBid();
    PriceLevel* bestAsk = book.getBestAsk();

    if (bestBid == nullptr || bestAsk == nullptr) return false;
    if (bestBid->price != 60) return false;
    if (bestAsk->price != 65) return false;
    if (book.getSpread() != 5) return false;

    return true;
}

bool test_parse_order_then_delete() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    // Add order
    const unsigned char add_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x01, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,  // NEW_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x64, 0x00, 0x00, 0x00,  // price = 100
        0x32, 0x00, 0x00, 0x00,  // quantity = 50
        0x01  // BUY
    };

    parser.parse_dgram(reinterpret_cast<const char*>(add_buffer), sizeof(add_buffer));
    if (book.handleDGram(parser.output_dgram) != 0) return false;
    if (book.orderIdToOrderMap.size() != 1) return false;

    // Delete order
    const unsigned char del_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x02, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x02,  // DELETE_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x00, 0x00, 0x00, 0x00,  // price (ignored)
        0x00, 0x00, 0x00, 0x00,  // quantity (ignored)
        0x01  // side (ignored)
    };

    parser.parse_dgram(reinterpret_cast<const char*>(del_buffer), sizeof(del_buffer));
    if (book.handleDGram(parser.output_dgram) != 0) return false;

    if (!book.orderIdToOrderMap.empty()) return false;
    if (!book.priceToPLOMap.empty()) return false;

    return true;
}

bool test_parse_order_then_trade() {
    mcast_parser parser("239.0.0.1", 0);
    OrderBook book;

    // Add order
    const unsigned char add_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x01, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,  // NEW_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x64, 0x00, 0x00, 0x00,  // price = 100
        0x32, 0x00, 0x00, 0x00,  // quantity = 50
        0x01  // BUY
    };

    parser.parse_dgram(reinterpret_cast<const char*>(add_buffer), sizeof(add_buffer));
    if (book.handleDGram(parser.output_dgram) != 0) return false;

    // Partial trade
    const unsigned char trade_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x02, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x04,  // TRADE
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x64, 0x00, 0x00, 0x00,  // price = 100
        0x14, 0x00, 0x00, 0x00,  // quantity = 20
        0x01  // BUY
    };

    parser.parse_dgram(reinterpret_cast<const char*>(trade_buffer), sizeof(trade_buffer));
    if (book.handleDGram(parser.output_dgram) != 0) return false;

    // Should have 30 remaining
    if (book.orderIdToOrderMap.size() != 1) return false;
    if (book.orderIdToOrderMap[1].quantity != 30) return false;
    if (book.getBestBid()->total_qty != 30) return false;

    return true;
}

// ============================================================================
// Main
// ============================================================================

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "    OrderBook Integration Tests         " << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;

    RUN_TEST(test_parse_and_add_single_order);
    RUN_TEST(test_parse_multiple_orders_sequence);
    RUN_TEST(test_parse_order_then_delete);
    RUN_TEST(test_parse_order_then_trade);

    print_summary();

    for (const auto& result : test_results) {
        if (!result.passed) return 1;
    }

    return 0;
}