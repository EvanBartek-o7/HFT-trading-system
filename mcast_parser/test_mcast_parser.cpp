#include <cassert>
#include <cstring>
#include <iostream>
#include <cstdint>
#include <vector>
#include <functional>

#include "mcast_parser.hpp"

constexpr uint64_t EXPECTED_MAGIC = 0x2148534952494f47ULL; // "GOIRISH!"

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
// Single Message Tests
// ============================================================================

bool test_parse_single_new_order() {
    mcast_parser parser("239.0.0.1", 0);

    // new_order message: header (23 bytes) + order_id (8) + symbol (4) + side (1) + quantity (4) + price (4) + flags (1) = 45 bytes
    const unsigned char raw_buffer[] = {
        // Header (23 bytes)
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,  // magic "GOIRISH!"
        0x2d, 0x00,                                      // length = 45
        0x01, 0x00, 0x00, 0x00,                          // seq_num = 1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // timestamp = 0
        0x01,                                            // msg_type = NEW_ORDER
        // Body
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x02, 0x00, 0x00, 0x00,                          // symbol = 2
        0x01,                                            // side = BUY
        0x64, 0x00, 0x00, 0x00,                          // quantity = 100
        0x50, 0x00, 0x00, 0x00,                          // price = 80
        0x00                                             // flags = 0
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 1) return false;
    if (messages[0].msg_type != MSG_TYPE::NEW_ORDER) return false;
    if (messages[0].seq_num != 1) return false;

    const auto& msg = std::get<new_order>(messages[0].message);
    if (msg.order_id != 1) return false;
    if (msg.symbol != 2) return false;
    if (msg.side != SIDE::BUY) return false;
    if (msg.quantity != 100) return false;
    if (msg.price != 80) return false;

    return true;
}

bool test_parse_single_delete_order() {
    mcast_parser parser("239.0.0.1", 0);

    // delete_order message: header (23 bytes) + order_id (8) = 31 bytes
    const unsigned char raw_buffer[] = {
        // Header (23 bytes)
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,  // magic
        0x1f, 0x00,                                      // length = 31
        0x05, 0x00, 0x00, 0x00,                          // seq_num = 5
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // timestamp
        0x02,                                            // msg_type = DELETE_ORDER
        // Body
        0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00   // order_id = 10
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 1) return false;
    if (messages[0].msg_type != MSG_TYPE::DELETE_ORDER) return false;
    if (messages[0].seq_num != 5) return false;

    const auto& msg = std::get<delete_order>(messages[0].message);
    if (msg.order_id != 10) return false;

    return true;
}

bool test_parse_single_modify_order() {
    mcast_parser parser("239.0.0.1", 0);

    // modify_order: header (23) + order_id (8) + side (1) + quantity (4) + price (4) = 40 bytes
    const unsigned char raw_buffer[] = {
        // Header
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x28, 0x00,                                      // length = 40
        0x0a, 0x00, 0x00, 0x00,                          // seq_num = 10
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x03,                                            // msg_type = MODIFY_ORDER
        // Body
        0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 5
        0x02,                                            // side = SELL
        0xc8, 0x00, 0x00, 0x00,                          // quantity = 200
        0x5a, 0x00, 0x00, 0x00                           // price = 90
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 1) return false;
    if (messages[0].msg_type != MSG_TYPE::MODIFY_ORDER) return false;

    const auto& msg = std::get<modify_order>(messages[0].message);
    if (msg.order_id != 5) return false;
    if (msg.side != SIDE::SELL) return false;
    if (msg.quantity != 200) return false;
    if (msg.price != 90) return false;

    return true;
}

bool test_parse_single_trade() {
    mcast_parser parser("239.0.0.1", 0);

    // trade: header (23) + order_id (8) + quantity (4) + price (4) = 39 bytes
    const unsigned char raw_buffer[] = {
        // Header
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x27, 0x00,                                      // length = 39
        0x14, 0x00, 0x00, 0x00,                          // seq_num = 20
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x04,                                            // msg_type = TRADE
        // Body
        0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 3
        0x32, 0x00, 0x00, 0x00,                          // quantity = 50
        0x55, 0x00, 0x00, 0x00                           // price = 85
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 1) return false;
    if (messages[0].msg_type != MSG_TYPE::TRADE) return false;

    const auto& msg = std::get<trade>(messages[0].message);
    if (msg.order_id != 3) return false;
    if (msg.quantity != 50) return false;
    if (msg.price != 85) return false;

    return true;
}

bool test_parse_heartbeat() {
    mcast_parser parser("239.0.0.1", 0);

    // heartbeat: header only (23 bytes)
    const unsigned char raw_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x17, 0x00,                                      // length = 23
        0x63, 0x00, 0x00, 0x00,                          // seq_num = 99
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00                                             // msg_type = HEARTBEAT
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 1) return false;
    if (messages[0].msg_type != MSG_TYPE::HEARTBEAT) return false;
    if (messages[0].seq_num != 99) return false;

    return true;
}

// ============================================================================
// Snapshot Tests
// ============================================================================

bool test_parse_single_snapshot_info() {
    mcast_parser parser("239.0.0.1", 0);

    // snapshot_info: header (23) + symbol (4) + bid_count (4) + ask_count (4) + last_md_seq_num (4) = 39 bytes
    // Raw packet: 53:4e:41:50:53:48:4f:54:27:0:0:0:0:0:e1:d2:72:a0:f7:73:6:0:6:1:0:0:0:9:0:0:0:7:0:0:0:38:60:aa:a
    const unsigned char raw_buffer[] = {
        // Header (23 bytes) - magic is "SNAPSHOT" not "GOIRISH!"
        0x53, 0x4e, 0x41, 0x50, 0x53, 0x48, 0x4f, 0x54,  // magic "SNAPSHOT"
        0x27, 0x00,                                       // length = 39 (0x0027)
        0x00, 0x00, 0x00, 0x00,                          // seq_num = 0
        0xe1, 0xd2, 0x72, 0xa0, 0xf7, 0x73, 0x06, 0x00,  // timestamp
        0x06,                                             // msg_type = 6 (SNAPSHOT_INFO)
        // Body (16 bytes)
        0x01, 0x00, 0x00, 0x00,                          // symbol = 1
        0x09, 0x00, 0x00, 0x00,                          // bid_count = 9
        0x07, 0x00, 0x00, 0x00,                          // ask_count = 7
        0x38, 0x60, 0xaa, 0x0a                           // last_md_seq_num = 0x0aaa6038 = 178,610,232
    };

    auto snapshots = parser.parse_snapshot_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (snapshots.size() != 1) {
        std::cerr << "Expected 1 snapshot, got " << snapshots.size() << std::endl;
        return false;
    }
    
    const auto& snap = snapshots[0];
    if (snap.header.msg_type != MSG_TYPE::SNAPSHOT_INFO) {
        std::cerr << "Expected SNAPSHOT_INFO msg_type, got " << static_cast<int>(snap.header.msg_type) << std::endl;
        return false;
    }
    if (snap.header.seq_num != 0) {
        std::cerr << "Expected seq_num 0, got " << snap.header.seq_num << std::endl;
        return false;
    }
    if (snap.symbol != 1) {
        std::cerr << "Expected symbol 1, got " << snap.symbol << std::endl;
        return false;
    }
    if (snap.bid_count != 9) {
        std::cerr << "Expected bid_count 9, got " << snap.bid_count << std::endl;
        return false;
    }
    if (snap.ask_count != 7) {
        std::cerr << "Expected ask_count 7, got " << snap.ask_count << std::endl;
        return false;
    }
    if (snap.last_md_seq_num != 178610232) {
        std::cerr << "Expected last_md_seq_num 178610232, got " << snap.last_md_seq_num << std::endl;
        return false;
    }

    return true;
}

bool test_parse_two_snapshots_in_one_packet() {
    mcast_parser parser("239.0.0.1", 0);

    // Full packet with both snapshots
    // First:  53:4e:41:50:53:48:4f:54:27:0:0:0:0:0:e1:d2:72:a0:f7:73:6:0:6:1:0:0:0:9:0:0:0:7:0:0:0:38:60:aa:a
    // Second: 53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:99:df:72:a0:f7:73:6:0:1:de:a6:6e:64:f7:73:6:0:1:0:0:0:1:62:0:0:0:b6:2b:0:0:0
    const unsigned char raw_buffer[] = {
        // First snapshot (39 bytes)
        0x53, 0x4e, 0x41, 0x50, 0x53, 0x48, 0x4f, 0x54,  // "SNAPSHOT"
        0x27, 0x00,                                       // length = 39
        0x00, 0x00, 0x00, 0x00,                          // seq_num = 0
        0xe1, 0xd2, 0x72, 0xa0, 0xf7, 0x73, 0x06, 0x00,  // timestamp
        0x06,                                             // msg_type = SNAPSHOT_INFO
        0x01, 0x00, 0x00, 0x00,                          // symbol = 1
        0x09, 0x00, 0x00, 0x00,                          // bid_count = 9
        0x07, 0x00, 0x00, 0x00,                          // ask_count = 7
        0x38, 0x60, 0xaa, 0x0a,                          // last_md_seq_num = 178,610,232

        // Second packet (45 bytes) - This is actually a NEW_ORDER message, not a snapshot!
        // The msg_type is 0x01 (NEW_ORDER), not 0x06 (SNAPSHOT_INFO)
        0x53, 0x4e, 0x41, 0x50, 0x53, 0x48, 0x4f, 0x54,  // "SNAPSHOT"
        0x2d, 0x00,                                       // length = 45 (0x002d)
        0x00, 0x00, 0x00, 0x00,                          // seq_num = 0
        0x99, 0xdf, 0x72, 0xa0, 0xf7, 0x73, 0x06, 0x00,  // timestamp
        0x01,                                             // msg_type = 1 (NEW_ORDER, not SNAPSHOT_INFO!)
        0xde, 0xa6, 0x6e, 0x64, 0xf7, 0x73, 0x06, 0x00,  // order_id
        0x01, 0x00, 0x00, 0x00,                          // symbol = 1
        0x01, 0x00, 0x00, 0x00,                          // side (or padding)
        0x62, 0x00, 0x00, 0x00,                          // quantity = 98
        0xb6, 0x2b, 0x00, 0x00                           // price = 11,190
    };

    auto snapshots = parser.parse_snapshot_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    // The parse_snapshot_packet should only successfully parse the first message
    // because the second one has msg_type = 1 (NEW_ORDER), not 6 (SNAPSHOT_INFO)
    if (snapshots.size() != 1) {
        std::cerr << "Expected 1 snapshot (second message is NEW_ORDER), got " << snapshots.size() << std::endl;
        return false;
    }
    
    const auto& snap = snapshots[0];
    if (snap.header.msg_type != MSG_TYPE::SNAPSHOT_INFO) {
        std::cerr << "Expected SNAPSHOT_INFO, got " << static_cast<int>(snap.header.msg_type) << std::endl;
        return false;
    }
    if (snap.symbol != 1) {
        std::cerr << "Expected symbol 1, got " << snap.symbol << std::endl;
        return false;
    }
    if (snap.bid_count != 9) {
        std::cerr << "Expected bid_count 9, got " << snap.bid_count << std::endl;
        return false;
    }
    if (snap.ask_count != 7) {
        std::cerr << "Expected ask_count 7, got " << snap.ask_count << std::endl;
        return false;
    }
    if (snap.last_md_seq_num != 178610232) {
        std::cerr << "Expected last_md_seq_num 178610232, got " << snap.last_md_seq_num << std::endl;
        return false;
    }

    return true;
}

// ============================================================================
// Multiple Messages Tests
// ============================================================================

bool test_parse_two_new_orders_in_one_packet() {
    mcast_parser parser("239.0.0.1", 0);

    // Two new_order messages back to back (45 bytes each = 90 bytes total)
    const unsigned char raw_buffer[] = {
        // First new_order
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,                                      // length = 45
        0x01, 0x00, 0x00, 0x00,                          // seq_num = 1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,                                            // msg_type = NEW_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x01, 0x00, 0x00, 0x00,                          // symbol = 1
        0x01,                                            // side = BUY
        0x64, 0x00, 0x00, 0x00,                          // quantity = 100
        0x50, 0x00, 0x00, 0x00,                          // price = 80
        0x00,                                            // flags

        // Second new_order
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,                                      // length = 45
        0x02, 0x00, 0x00, 0x00,                          // seq_num = 2
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,                                            // msg_type = NEW_ORDER
        0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 2
        0x01, 0x00, 0x00, 0x00,                          // symbol = 1
        0x02,                                            // side = SELL
        0xc8, 0x00, 0x00, 0x00,                          // quantity = 200
        0x5a, 0x00, 0x00, 0x00,                          // price = 90
        0x00                                             // flags
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 2) return false;

    // First message
    if (messages[0].msg_type != MSG_TYPE::NEW_ORDER) return false;
    if (messages[0].seq_num != 1) return false;
    const auto& msg1 = std::get<new_order>(messages[0].message);
    if (msg1.order_id != 1) return false;
    if (msg1.side != SIDE::BUY) return false;
    if (msg1.quantity != 100) return false;
    if (msg1.price != 80) return false;

    // Second message
    if (messages[1].msg_type != MSG_TYPE::NEW_ORDER) return false;
    if (messages[1].seq_num != 2) return false;
    const auto& msg2 = std::get<new_order>(messages[1].message);
    if (msg2.order_id != 2) return false;
    if (msg2.side != SIDE::SELL) return false;
    if (msg2.quantity != 200) return false;
    if (msg2.price != 90) return false;

    return true;
}

bool test_parse_mixed_messages_in_one_packet() {
    mcast_parser parser("239.0.0.1", 0);

    // new_order (45) + trade (39) + delete_order (31) = 115 bytes
    const unsigned char raw_buffer[] = {
        // new_order
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,                                      // length = 45
        0x01, 0x00, 0x00, 0x00,                          // seq_num = 1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01,                                            // NEW_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x01, 0x00, 0x00, 0x00,                          // symbol = 1
        0x01,                                            // BUY
        0x64, 0x00, 0x00, 0x00,                          // qty = 100
        0x50, 0x00, 0x00, 0x00,                          // price = 80
        0x00,

        // trade
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x27, 0x00,                                      // length = 39
        0x02, 0x00, 0x00, 0x00,                          // seq_num = 2
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x04,                                            // TRADE
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x32, 0x00, 0x00, 0x00,                          // qty = 50
        0x50, 0x00, 0x00, 0x00,                          // price = 80

        // delete_order
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x1f, 0x00,                                      // length = 31
        0x03, 0x00, 0x00, 0x00,                          // seq_num = 3
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x02,                                            // DELETE_ORDER
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00   // order_id = 1
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 3) return false;

    if (messages[0].msg_type != MSG_TYPE::NEW_ORDER) return false;
    if (messages[0].seq_num != 1) return false;

    if (messages[1].msg_type != MSG_TYPE::TRADE) return false;
    if (messages[1].seq_num != 2) return false;
    const auto& trade_msg = std::get<trade>(messages[1].message);
    if (trade_msg.order_id != 1) return false;
    if (trade_msg.quantity != 50) return false;

    if (messages[2].msg_type != MSG_TYPE::DELETE_ORDER) return false;
    if (messages[2].seq_num != 3) return false;
    const auto& del_msg = std::get<delete_order>(messages[2].message);
    if (del_msg.order_id != 1) return false;

    return true;
}

bool test_parse_three_trades_in_one_packet() {
    mcast_parser parser("239.0.0.1", 0);

    // Three trade messages (39 bytes each = 117 bytes)
    const unsigned char raw_buffer[] = {
        // Trade 1
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x27, 0x00,
        0x0a, 0x00, 0x00, 0x00,                          // seq_num = 10
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x04,
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 1
        0x0a, 0x00, 0x00, 0x00,                          // qty = 10
        0x64, 0x00, 0x00, 0x00,                          // price = 100

        // Trade 2
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x27, 0x00,
        0x0b, 0x00, 0x00, 0x00,                          // seq_num = 11
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x04,
        0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 2
        0x14, 0x00, 0x00, 0x00,                          // qty = 20
        0x65, 0x00, 0x00, 0x00,                          // price = 101

        // Trade 3
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x27, 0x00,
        0x0c, 0x00, 0x00, 0x00,                          // seq_num = 12
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x04,
        0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // order_id = 3
        0x1e, 0x00, 0x00, 0x00,                          // qty = 30
        0x66, 0x00, 0x00, 0x00                           // price = 102
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));

    if (messages.size() != 3) return false;

    // Check sequence numbers are sequential
    if (messages[0].seq_num != 10) return false;
    if (messages[1].seq_num != 11) return false;
    if (messages[2].seq_num != 12) return false;

    // Check all are trades
    for (const auto& msg : messages) {
        if (msg.msg_type != MSG_TYPE::TRADE) return false;
    }

    // Check quantities
    if (std::get<trade>(messages[0].message).quantity != 10) return false;
    if (std::get<trade>(messages[1].message).quantity != 20) return false;
    if (std::get<trade>(messages[2].message).quantity != 30) return false;

    return true;
}

// ============================================================================
// Edge Cases
// ============================================================================

bool test_parse_empty_buffer() {
    mcast_parser parser("239.0.0.1", 0);

    auto messages = parser.parse_packet(nullptr, 0);
    if (!messages.empty()) return false;

    return true;
}

bool test_parse_buffer_too_small() {
    mcast_parser parser("239.0.0.1", 0);

    const unsigned char raw_buffer[] = {0x47, 0x4f, 0x49};  // Only 3 bytes

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));
    if (!messages.empty()) return false;

    return true;
}

bool test_parse_invalid_length() {
    mcast_parser parser("239.0.0.1", 0);

    // Header with length larger than buffer
    const unsigned char raw_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0xff, 0x00,                                      // length = 255 (too big)
        0x01, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01
    };

    auto messages = parser.parse_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));
    
    // Should fail gracefully
    if (!messages.empty()) return false;

    return true;
}

bool test_parse_snapshot_empty_buffer() {
    mcast_parser parser("239.0.0.1", 0);

    auto snapshots = parser.parse_snapshot_packet(nullptr, 0);
    if (!snapshots.empty()) return false;

    return true;
}

bool test_parse_snapshot_buffer_too_small() {
    mcast_parser parser("239.0.0.1", 0);

    const unsigned char raw_buffer[] = {0x53, 0x4e, 0x41};  // Only 3 bytes

    auto snapshots = parser.parse_snapshot_packet(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));
    if (!snapshots.empty()) return false;

    return true;
}

// ============================================================================
// Main
// ============================================================================

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "       mcast_parser Unit Tests          " << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;

    // Single message tests
    RUN_TEST(test_parse_single_new_order);
    RUN_TEST(test_parse_single_delete_order);
    RUN_TEST(test_parse_single_modify_order);
    RUN_TEST(test_parse_single_trade);
    RUN_TEST(test_parse_heartbeat);

    // Snapshot tests
    RUN_TEST(test_parse_single_snapshot_info);
    RUN_TEST(test_parse_two_snapshots_in_one_packet);

    // Multiple messages tests
    RUN_TEST(test_parse_two_new_orders_in_one_packet);
    RUN_TEST(test_parse_mixed_messages_in_one_packet);
    RUN_TEST(test_parse_three_trades_in_one_packet);

    // Edge cases
    RUN_TEST(test_parse_empty_buffer);
    RUN_TEST(test_parse_buffer_too_small);
    RUN_TEST(test_parse_invalid_length);
    RUN_TEST(test_parse_snapshot_empty_buffer);
    RUN_TEST(test_parse_snapshot_buffer_too_small);

    print_summary();

    for (const auto& result : test_results) {
        if (!result.passed) return 1;
    }

    return 0;
}