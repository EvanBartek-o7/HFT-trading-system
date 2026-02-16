#include "mcast_parser.hpp"
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cstring>

MarketDataHandler::MarketDataHandler(const std::string& snapshots_file, const std::string& trades_file)
    : last_live_seq_num_(0), last_replay_seq_num_(0), caught_up_(false), 
      caught_up_printed_(false), packet_count_(0), message_count_(0) {
    
    snapshots_file_.open(snapshots_file, std::ios::out | std::ios::trunc);
    if (!snapshots_file_.is_open()) {
        throw std::runtime_error("Cannot open snapshots file: " + snapshots_file);
    }
    snapshots_file_ << "Symbol,SeqNum,BidQty,BidPrice,AskQty,AskPrice\n";
    snapshots_file_.flush();
    
    trades_file_.open(trades_file, std::ios::out | std::ios::trunc);
    if (!trades_file_.is_open()) {
        throw std::runtime_error("Cannot open trades file: " + trades_file);
    }
    trades_file_ << "SeqNum,OrderID,Symbol,AggressorSide,TradeQty,TradePrice,Timestamp\n";
    trades_file_.flush();
    
    std::cout << "CSV files initialized: " << snapshots_file << ", " << trades_file << std::endl;
}

MarketDataHandler::~MarketDataHandler() {
    flushFiles();
    if (snapshots_file_.is_open()) snapshots_file_.close();
    if (trades_file_.is_open()) trades_file_.close();
}

void MarketDataHandler::flushFiles() {
    if (snapshots_file_.is_open()) {
        snapshots_file_.flush();
    }
    if (trades_file_.is_open()) {
        trades_file_.flush();
    }
}

std::string MarketDataHandler::symbolToString(uint32_t symbol) const {
    char chars[5] = {0, 0, 0, 0, 0};
    for (int i = 0; i < 4; ++i) {
        char c = (symbol >> (i * 8)) & 0xFF;
        if (c != 0) {
            chars[i] = c;
        }
    }
    return std::string(chars);
}

void MarketDataHandler::processPacket(const char* buffer, std::size_t length, bool is_replay) {
    packet_count_++;
    std::size_t offset = 0;
    
    while (offset < length) {
        if (length - offset < sizeof(MDHeader)) {
            break;
        }
        
        const MDHeader* header = reinterpret_cast<const MDHeader*>(buffer + offset);
        
        if (header->magic_number != MAGIC_NUMBER_FROM_BYTES && 
            header->magic_number != SNAPSHOT_MAGIC_NUMBER) {
            static int error_count = 0;
            if (error_count++ < 1) {
                std::cerr << "Invalid magic number: 0x" << std::hex << header->magic_number 
                         << std::dec << " (expected: 0x" << std::hex << MAGIC_NUMBER_FROM_BYTES 
                         << " or 0x" << SNAPSHOT_MAGIC_NUMBER << std::dec << ")" << std::endl;
                
                std::cerr << "First 16 bytes: ";
                for (std::size_t i = 0; i < 16 && i < length; ++i) {
                    std::cerr << std::hex << std::setw(2) << std::setfill('0') 
                             << (int)(unsigned char)buffer[i] << " ";
                }
                std::cerr << std::dec << std::endl;
            }
            break;
        }
        
        if (offset + header->msg_length > length) {
            std::cerr << "Warning: Incomplete message at end of packet" << std::endl;
            break;
        }
        
        if (is_replay) {
            last_replay_seq_num_ = header->seq_num;
        } else {
            last_live_seq_num_ = header->seq_num;
        }
        
        processMessage(buffer, offset, header->msg_type, header->seq_num, header->timestamp, is_replay);
        message_count_++;
        
        offset += header->msg_length;
    }
}

void MarketDataHandler::processMessage(const char* buffer, std::size_t offset, uint8_t msg_type,
                                      uint32_t seq_num, uint64_t timestamp, bool is_replay) {
    
    switch (msg_type) {
        case MSG_TYPE_HEARTBEAT:
            // Nothing to do
            break;
            
        case MSG_TYPE_NEW_ORDER: {
            // Reads whole message without header
            struct {
                uint64_t order_id;
                uint32_t symbol;
                uint8_t side;
                uint32_t quantity;
                uint32_t price_unsigned;
            } __attribute__((packed)) *data = 
                (decltype(data))(buffer + offset + sizeof(MDHeader));
            
            int32_t price;
            std::memcpy(&price, &data->price_unsigned, sizeof(price));
            
            auto it = books_.find(data->symbol);
            if (it == books_.end()) {
                it = books_.emplace(data->symbol, OrderBook(data->symbol)).first;
            }
            it->second.addOrder(data->order_id, data->side, data->quantity, price);
            break;
        }
        
        case MSG_TYPE_DELETE_ORDER: {
            uint64_t order_id;
            std::memcpy(&order_id, buffer + offset + sizeof(MDHeader), sizeof(order_id));
            
            for (auto& [_, book] : books_) {
                book.deleteOrder(order_id);
            }
            break;
        }
        
        case MSG_TYPE_MODIFY_ORDER: {
            struct {
                uint64_t order_id;
                uint8_t side;
                uint32_t quantity;
                uint32_t price_unsigned;
            } __attribute__((packed)) *data = 
                (decltype(data))(buffer + offset + sizeof(MDHeader));
            
            int32_t price;
            std::memcpy(&price, &data->price_unsigned, sizeof(price));
            
            for (auto& [_, book] : books_) {
                book.modifyOrder(data->order_id, data->side, data->quantity, price);
            }
            break;
        }

        case MSG_TYPE_TRADE: {
            // INDIVIDUAL TRADE MESSAGES - Remove quantity from the resting order
            struct {
                uint64_t order_id;
                uint32_t quantity;
                uint32_t price_unsigned;
            } __attribute__((packed)) *data = 
                (decltype(data))(buffer + offset + sizeof(MDHeader));
            
            int32_t price;
            std::memcpy(&price, &data->price_unsigned, sizeof(price));
            
            // Find the order and remove the traded quantity
            bool found = false;
            for (auto& [symbol, book] : books_) {
                // Check bids first (descending price)
                for (const auto& [bid_price, level] : book.getBids()) {
                    const auto& orders = level.getOrders();
                    auto order_it = orders.find(data->order_id);
                    if (order_it != orders.end()) {
                        // Found the order on the bid side
                        uint32_t current_qty = order_it->second;
                        
                        if (data->quantity == current_qty) {
                            // Fully filled - remove the order
                            const_cast<OrderBook&>(book).deleteOrder(data->order_id);
                        } 
                        else if (data->quantity > current_qty) {
                            std::exit(EXIT_FAILURE);
                        }
                        else {
                            // Partially filled - update quantity
                            uint32_t new_qty = current_qty - data->quantity;
                            const_cast<PriceLevel&>(level).modifyOrder(data->order_id, new_qty);
                        }
                        found = true;
                        break;
                    }
                }
                
                if (!found) {
                    // Check asks (ascending price)
                    for (const auto& [ask_price, level] : book.getAsks()) {
                        const auto& orders = level.getOrders();
                        auto order_it = orders.find(data->order_id);
                        if (order_it != orders.end()) {
                            // Found the order on the ask side
                            uint32_t current_qty = order_it->second;
                            
                            if (data->quantity == current_qty) {
                                // Fully filled - remove the order
                                const_cast<OrderBook&>(book).deleteOrder(data->order_id);
                            } else {
                                // Partially filled - update quantity
                                uint32_t new_qty = current_qty - data->quantity;
                                const_cast<PriceLevel&>(level).modifyOrder(data->order_id, new_qty);
                            }
                            found = true;
                            break;
                        }
                    }
                }
                
                if (found) {
                    break;
                }
            }
            
            // DO NOT LOG individual TRADE messages
            // These are aggregated in TRADE_SUMMARY messages
            break;
        }

        case MSG_TYPE_TRADE_SUMMARY: {
            struct {
                uint32_t symbol;
                uint8_t aggressor_side;
                uint32_t total_quantity;
                uint32_t last_price_unsigned;
            } __attribute__((packed)) *data = 
                (decltype(data))(buffer + offset + sizeof(MDHeader));
            
            int32_t last_price;
            std::memcpy(&last_price, &data->last_price_unsigned, sizeof(last_price));
            
            // ONLY log trade summaries from the LIVE feed AFTER catching up
            // This prevents double-counting from replay feed
            if (!is_replay && caught_up_) {
                // Use a unique order ID based on seq_num
                uint64_t summary_order_id = static_cast<uint64_t>(seq_num);
                
                trades_file_ << seq_num << "," << summary_order_id << "," << data->symbol << ","
                            << static_cast<int>(data->aggressor_side) << ","
                            << data->total_quantity << "," << last_price << ","
                            << timestamp << "\n";
                trades_file_.flush();
            }
            break;
        }
        
        case MSG_TYPE_SNAPSHOT_INFO: {
            struct {
                uint32_t symbol;
                uint32_t bid_count;
                uint32_t ask_count;
                uint32_t last_md_seq_num;
            } __attribute__((packed)) *data = 
                (decltype(data))(buffer + offset + sizeof(MDHeader));
            
            auto it = books_.find(data->symbol);
            if (it == books_.end()) {
                it = books_.emplace(data->symbol, OrderBook(data->symbol)).first;
            } else {
                it->second.clear();
            }
            
            snapshot_targets_[data->symbol] = std::make_pair(data->bid_count, data->ask_count);
            
            // Check if caught up
            if (data->last_md_seq_num <= last_live_seq_num_) {
                if (!caught_up_) {
                    caught_up_ = true;
                    if (!caught_up_printed_) {
                        caught_up_printed_ = true;
                        std::cout << "\n✓ Caught up! Replay seq: " << data->last_md_seq_num 
                                  << ", Live seq: " << last_live_seq_num_ << "\n"
                                  << "Now processing live market data...\n\n";
                    }
                }
            } else {
                // Still replaying
                if (!caught_up_printed_) {
                    std::cout << "Processing replay... seq: " << data->last_md_seq_num 
                              << "/" << last_live_seq_num_ << "\r";
                    std::cout.flush();
                }
            }
            break;
        }
    }
    
    // Log BBO for snapshots - using TOTAL QUANTITY (not order counts)
    // Only log from LIVE feed after catching up
    if (!is_replay && caught_up_ && msg_type != MSG_TYPE_HEARTBEAT) {
        for (const auto& [symbol, book] : books_) {
            auto [bid_qty, bid_price, ask_qty, ask_price] = book.getBestBidAsk();
            
            snapshots_file_ << symbol << "," << seq_num << ","
                           << bid_qty << "," << bid_price << ","
                           << ask_qty << "," << ask_price << "\n";
        }
        // Flush periodically
        static int flush_counter = 0;
        if (++flush_counter % 10 == 0) {
            snapshots_file_.flush();
        }
    }
}