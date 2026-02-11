#pragma once
#include <cstdint>
#include <fstream>
#include <string>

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
    uint32_t symbol;
    uint32_t seq_num;

    int32_t  bid_price;
    uint32_t bid_qty;
    int32_t  ask_price;
    uint32_t ask_qty;

    uint32_t cumulative_volume;
};

// =====================
// Trade Record
// =====================

struct TradeRecord {
    uint32_t seq_num;
    uint64_t order_id;
    uint32_t symbol;
    char     aggressor_side;  // 'B' for buy, 'S' for sell
    uint32_t trade_qty;
    int32_t  trade_price;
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