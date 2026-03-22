#ifndef DATA_HANDLER_HPP
#define DATA_HANDLER_HPP

#include "orderBook.hpp"
#include <fstream>
#include <unordered_map>
#include <string>
#include <cstdint>
#include <cstddef>
#include <iostream>
#include <iomanip>
#include "dgram.hpp"
#include "types.hpp"

// Message type constants
constexpr uint8_t MSG_TYPE_HEARTBEAT = 0;
constexpr uint8_t MSG_TYPE_NEW_ORDER = 1;
constexpr uint8_t MSG_TYPE_DELETE_ORDER = 2;
constexpr uint8_t MSG_TYPE_MODIFY_ORDER = 3;
constexpr uint8_t MSG_TYPE_TRADE = 4;
constexpr uint8_t MSG_TYPE_TRADE_SUMMARY = 5;
constexpr uint8_t MSG_TYPE_SNAPSHOT_INFO = 6;

// Magic numbers - match the actual wire format
constexpr uint64_t MAGIC_NUMBER_FROM_BYTES = 
    (static_cast<uint64_t>(MAGIC_BYTES[0]) << 0) |
    (static_cast<uint64_t>(MAGIC_BYTES[1]) << 8) |
    (static_cast<uint64_t>(MAGIC_BYTES[2]) << 16) |
    (static_cast<uint64_t>(MAGIC_BYTES[3]) << 24) |
    (static_cast<uint64_t>(MAGIC_BYTES[4]) << 32) |
    (static_cast<uint64_t>(MAGIC_BYTES[5]) << 40) |
    (static_cast<uint64_t>(MAGIC_BYTES[6]) << 48) |
    (static_cast<uint64_t>(MAGIC_BYTES[7]) << 56);


class MarketDataHandler {
public:
    MarketDataHandler(const std::string& snapshots_file, const std::string& trades_file);
    ~MarketDataHandler();
    
    void processPacket(const char* buffer, std::size_t length, bool is_replay);
    void processMessage(const char* buffer, MSG_TYPE msg_type, uint32_t seq_num, uint64_t timestamp, bool is_snapshot);
    void clearBooks();
    void flushFiles();
    
    uint64_t getPacketCount() const { return packet_count_; }
    uint64_t getMessageCount() const { return message_count_; }
    SeqNum getLastLiveSeqNum() const { return last_live_seq_num_; }
    SeqNum getLastSnapshotSeq() const { return last_snapshot_seq_; }
    bool isCaughtUp() const { return caught_up_; }
    
    const std::unordered_map<Symbol, OrderBook>& getBooks() const { return books_; }

    SeqNum last_live_seq_num_;
    SeqNum last_snapshot_seq_;
    bool caught_up_ = false;

private:
    std::unordered_map<Symbol, OrderBook> books_;
    std::unordered_map<Symbol, std::pair<Quantity, Quantity>> snapshot_targets_;

    bool caught_up_printed_;
    
    uint64_t packet_count_;
    uint64_t message_count_;
    
    std::ofstream snapshots_file_;
    std::ofstream trades_file_;
};

#endif // MCAST_PARSER_HPP