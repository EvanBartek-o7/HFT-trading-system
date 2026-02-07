#pragma once
#ifndef DGRAM_HPP
#define DGRAM_HPP

#include <cstdint>

#include <string>

extern const std::string GO_IRISH;
extern const uint64_t MAGIC_NUMBER;

extern const std::string SNAPSHOT;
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
    uint32_t seq_num;
    uint64_t timestamp;
    MSG_TYPE msg_type;
} __attribute__((packed));

struct DGram {
    md_header header;

    uint64_t order_id;
    int32_t  price;
    uint32_t quantity;
    SIDE     aggressor_side;
} __attribute__((packed));

#endif // DGRAM_HPP
