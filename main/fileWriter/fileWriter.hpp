#pragma once
#include <cstdint>
#include <fstream>
#include <string>
#include "types.hpp"

// =====================
// On-disk format
// =====================

constexpr uint32_t FILE_WRITER_MAGIC   = 0x46575254; // 'FWRT'
constexpr uint32_t FILE_WRITER_VERSION = 1;

struct FileWriterHeader {
    uint32_t magic;
    uint32_t version;
};

struct FileWriterRecord {
    Symbol   symbol;
    uint32_t seq_num;

    Price    bid_price;
    Quantity bid_qty;
    Price    ask_price;
    Quantity ask_qty;

    uint32_t cumulative_volume;
};

// =====================
// Trade Record
// =====================

struct TradeRecord {
    uint32_t seq_num;
    OrderId  order_id;
    Symbol   symbol;
    char     aggressor_side;  // 'B' for buy, 'S' for sell
    Quantity trade_qty;
    Price    trade_price;
    uint64_t timestamp;
};

// =====================
// Writers
// =====================

class FileWriter {
public:
    explicit FileWriter(const std::string& path);
    void write(const FileWriterRecord& rec);
    void flush() { out_.flush(); }

private:
    std::ofstream out_;
};

class TradeWriter {
public:
    explicit TradeWriter(const std::string& path);
    void write(const TradeRecord& rec);
    void flush() { out_.flush(); }

private:
    std::ofstream out_;
};