#pragma once
#ifndef DGRAM_HPP
#define DGRAM_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"

constexpr uint8_t MAGIC_BYTES[8] = {'G', 'O', 'I', 'R', 'I', 'S', 'H', '!'};
extern const uint64_t MAGIC_NUMBER;

constexpr uint8_t SNAPSHOT_MAGIC_BYTES[8] = {'S', 'N', 'A', 'P', 'S', 'H', 'O', 'T'};
extern const uint64_t SNAPSHOT_MAGIC_NUMBER;

enum class MSG_TYPE : uint8_t {
    HEARTBEAT = 0,
    NEW_ORDER = 1,
    DELETE_ORDER = 2,
    MODIFY_ORDER = 3,
    TRADE = 4,
    TRADE_SUMMARY = 5,
    SNAPSHOT_INFO = 6,
};

enum class SIDE : uint8_t {
    BUY  = 1,
    SELL = 2,
};

struct md_header {
    uint64_t magic_number;
    uint16_t length;
    SeqNum seq_num;
    uint64_t timestamp;
    MSG_TYPE msg_type;
} __attribute__((packed));

struct new_order {
    md_header header;
    OrderId order_id;
    Symbol symbol;
    SIDE side;
    Quantity quantity;
    Price price;
    uint8_t flags;
} __attribute__((packed));

struct delete_order {
    md_header header;
    OrderId order_id;
} __attribute__((packed));

struct modify_order {
    md_header header;
    OrderId order_id;
    SIDE side;
    Quantity quantity;
    Price price;
} __attribute__((packed));

struct trade {
    md_header header;
    OrderId order_id;
    Quantity quantity;
    Price price;
} __attribute__((packed));

struct trade_summary {
    md_header header;
    Symbol symbol;
    SIDE aggressor_side;
    Quantity total_quantity;
    Price last_price;
} __attribute__((packed));

struct snapshot_info {
    md_header header;
    Symbol symbol;
    Quantity bid_count;
    Quantity ask_count;
    SeqNum last_md_seq_num;
} __attribute__((packed));

static const uint16_t MAX_MSG_SIZE = std::max(sizeof(new_order), 
    std::max(sizeof(delete_order), 
    std::max(sizeof(modify_order), 
    std::max(sizeof(trade), 
    std::max(sizeof(trade_summary), sizeof(snapshot_info))))));

#endif // DGRAM_HPP