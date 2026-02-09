#include <iostream>
#include <cstring>

#include "orderBook.hpp"
#include "mcast_parser.hpp"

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
    std::cout << "=== Parsed DGram ===" << std::endl;
    std::cout << "  Magic:     0x" << std::hex << d.header.magic_number << std::dec << std::endl;
    std::cout << "  Length:    " << d.header.length << std::endl;
    std::cout << "  Seq Num:   " << d.header.seq_num << std::endl;
    std::cout << "  Timestamp: " << d.header.timestamp << std::endl;
    std::cout << "  Msg Type:  " << msg_type_to_string(d.header.msg_type) << std::endl;
    std::cout << "  Order ID:  " << d.order_id << std::endl;
    std::cout << "  Price:     " << d.price << std::endl;
    std::cout << "  Quantity:  " << d.quantity << std::endl;
    std::cout << "  Side:      " << side_to_string(d.aggressor_side) << std::endl;
    std::cout << "====================" << std::endl;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "   OrderBook Test: Parse and Add Order  " << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;

    // Create parser
    mcast_parser parser("239.0.0.1", 0);

    // Exact raw wire buffer you provided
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

    // Parse the raw buffer
    std::cout << "[Step 1] Parsing raw buffer (" << sizeof(raw_buffer) << " bytes)..." << std::endl;
    parser.parse_dgram(reinterpret_cast<const char*>(raw_buffer), sizeof(raw_buffer));
    std::cout << std::endl;

    const DGram& out = parser.output_dgram;
    print_dgram(out);
    std::cout << std::endl;

    // Create OrderBook and handle the DGram
    std::cout << "[Step 2] Creating OrderBook and adding order..." << std::endl;
    OrderBook book;
    int result = book.handleDGram(out);

    if (result == 0) {
        std::cout << "  Result: SUCCESS (order added)" << std::endl;
    } else {
        std::cout << "  Result: FAILED (error code: " << result << ")" << std::endl;
    }
    std::cout << std::endl;

    // Print the book
    std::cout << "[Step 3] Current OrderBook state:" << std::endl;
    book.printBook();
    std::cout << std::endl;

    // Print best bid/ask
    std::cout << "[Step 4] Best Bid/Ask:" << std::endl;
    PriceLevel* bestBid = book.getBestBid();
    PriceLevel* bestAsk = book.getBestAsk();

    if (bestBid) {
        std::cout << "  Best Bid: price=" << bestBid->price
                  << " qty=" << bestBid->total_qty
                  << " orders=" << bestBid->num_orders << std::endl;
    } else {
        std::cout << "  Best Bid: (none)" << std::endl;
    }

    if (bestAsk) {
        std::cout << "  Best Ask: price=" << bestAsk->price
                  << " qty=" << bestAsk->total_qty
                  << " orders=" << bestAsk->num_orders << std::endl;
    } else {
        std::cout << "  Best Ask: (none)" << std::endl;
    }

    int32_t spread = book.getSpread();
    if (spread >= 0) {
        std::cout << "  Spread:   " << spread << std::endl;
    } else {
        std::cout << "  Spread:   (no valid spread)" << std::endl;
    }

    std::cout << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "            TEST COMPLETE               " << std::endl;
    std::cout << "========================================" << std::endl;

    return 0;
}