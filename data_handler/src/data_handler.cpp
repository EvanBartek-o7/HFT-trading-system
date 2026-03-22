#include "data_handler.hpp"
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cstring>

MarketDataHandler::MarketDataHandler(const std::string& snapshots_file, const std::string& trades_file)
    : last_live_seq_num_(0), caught_up_(false), 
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

// void MarketDataHandler::processPacket(const char* buffer, std::size_t length, bool is_replay) {
//     packet_count_++;
//     std::size_t offset = 0;
    
//     while (offset < length) {
//         if (length - offset < sizeof(md_header)) {
//             break;
//         }
        
//         const md_header* header = reinterpret_cast<const md_header*>(buffer + offset);
        
//         // Error checking
//         if (header->magic_number != MAGIC_NUMBER_FROM_BYTES && 
//             header->magic_number != SNAPSHOT_MAGIC_NUMBER) {
//             static int error_count = 0;
//             if (error_count++ < 1) {
//                 std::cerr << "Invalid magic number: 0x" << std::hex << header->magic_number 
//                          << std::dec << " (expected: 0x" << std::hex << MAGIC_NUMBER_FROM_BYTES 
//                          << " or 0x" << SNAPSHOT_MAGIC_NUMBER << std::dec << ")" << std::endl;
                
//                 std::cerr << "First 16 bytes: ";
//                 for (std::size_t i = 0; i < 16 && i < length; ++i) {
//                     std::cerr << std::hex << std::setw(2) << std::setfill('0') 
//                              << (int)(unsigned char)buffer[i] << " ";
//                 }
//                 std::cerr << std::dec << std::endl;
//             }
//             break;
//         }
        
//         if (offset + header->length > length) {
//             std::cerr << "Warning: Incomplete message at end of packet" << std::endl;
//             break;
//         }

//         processMessage(buffer, offset, header->msg_type, header->seq_num, header->timestamp, is_replay);
    
//         message_count_++;    
//         offset += header->length;
//     }
// }

void MarketDataHandler::processPacket(const char* buffer, std::size_t length, bool is_snapshot) {
    packet_count_++;
    std::size_t offset = 0;
    
    while (offset < length) {
        if (length - offset < sizeof(md_header)) {
            break;
        }
        
        const md_header* header = reinterpret_cast<const md_header*>(buffer + offset);
        
        // Error checking
        if (header->magic_number != MAGIC_NUMBER && 
            header->magic_number != SNAPSHOT_MAGIC_NUMBER) {
            static int error_count = 0;
            if (error_count++ < 1) {
                std::cerr << "Invalid magic number: 0x" << std::hex << header->magic_number 
                         << std::dec << " (expected: 0x" << std::hex << MAGIC_NUMBER 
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
        
        if (offset + header->length > length) {
            std::cerr << "Warning: Incomplete message at end of packet" << std::endl;
            break;
        }

        std::cout << " MsgType: " << static_cast<int>(header->msg_type) << std::endl;

        // Handle SNAPSHOT_INFO specially to capture last_md_seq_num
        if (header->msg_type == MSG_TYPE::SNAPSHOT_INFO) {
            if (length - offset >= sizeof(snapshot_info)) {
                const snapshot_info* snap_info = reinterpret_cast<const snapshot_info*>(buffer + offset);
                last_snapshot_seq_ = SeqNum(snap_info->last_md_seq_num);
                
                std::cout << "Snapshot info: symbol=" << snap_info->symbol 
                          << ", bids=" << snap_info->bid_count
                          << ", asks=" << snap_info->ask_count
                          << ", target_seq=" << snap_info->last_md_seq_num << std::endl;
            }
            // Don't process snapshot_info as a regular message
            offset += header->length;
            continue;
        }

        // Process regular messages (NEW_ORDER, DELETE_ORDER, etc.)
        processMessage(buffer + offset, header->msg_type, SeqNum(header->seq_num).raw(), header->timestamp, is_snapshot);
    
        message_count_++;
        
        // Update last live sequence number for non-snapshot messages
        if (!is_snapshot && SeqNum(header->seq_num).raw() > 0) {
            last_live_seq_num_ = SeqNum(header->seq_num);
        }
        
        offset += header->length;
    }
}

void MarketDataHandler::processMessage(const char* buffer, MSG_TYPE msg_type, uint32_t seq_num, uint64_t timestamp, bool is_snapshot) {
    switch (msg_type) {
        case MSG_TYPE::HEARTBEAT:
            // Nothing to do
            break;
            
        case MSG_TYPE::NEW_ORDER: {
            const new_order* data = reinterpret_cast<const new_order*>(buffer);

            // std::cout << is_snapshot << "\nNew message: order_id=" << data->order_id 
            //               << ", symbol=" << data->symbol
            //               << ", side=" << static_cast<int>(data->side)
            //               << ", quantity=" << data->quantity 
            //               << ", price=" << data->price << std::endl;
            
            auto it = books_.find(Symbol(data->symbol));
            if (it == books_.end()) {
                it = books_.emplace(Symbol(data->symbol), OrderBook(Symbol(data->symbol))).first;
            }
            it->second.addOrder(OrderId(data->order_id), data->side, Quantity(data->quantity), Price(data->price));

            std::cout << "New Order: " << data->order_id << std::endl;
            break;
        }
        
        case MSG_TYPE::DELETE_ORDER: {
            const delete_order* data = reinterpret_cast<const delete_order*>(buffer);

            std::cout << "Delete order: order_id=" << data->order_id << std::endl;

            bool found = false;
            for (auto& [_, book] : books_) {
                if (book.hasOrder(OrderId(data->order_id))) {
                    book.deleteOrder(OrderId(data->order_id));
                    found = true;
                    break;
                }
            }

            if (!found) {
                std::cerr << "Warning: Order ID " << data->order_id << " not found for deletion" << std::endl;
            }

            std::cout << "Deleted Order: " << data->order_id << std::endl;
            break;
        }
        
        case MSG_TYPE::MODIFY_ORDER: {
            const modify_order* data = reinterpret_cast<const modify_order*>(buffer);

            // std::cout << "Modify order: order_id=" << data->order_id 
            //               << ", side=" << static_cast<int>(data->side)
            //               << ", quantity=" << data->quantity 
            //               << ", price=" << data->price << std::endl;
            
            bool found = false;
            for (auto& [_, book] : books_) {
                if (book.hasOrder(OrderId(data->order_id))) {
                    book.modifyOrder(OrderId(data->order_id), data->side, Quantity(data->quantity), Price(data->price));
                    found = true;
                    break;
                }
            }
            
            if (!found) {
                std::cerr << "Warning: Order ID " << data->order_id << " not found for modification" << std::endl;
            }

            std::cout << "Modified Order: " << data->order_id << std::endl;
            break;
        }

        case MSG_TYPE::TRADE: {
            const trade* data = reinterpret_cast<const trade*>(buffer);

            // std::cout << "Trade: order_id=" << data->order_id 
            //               << ", quantity=" << data->quantity 
            //               << ", price=" << data->price << std::endl;
            
            bool found = false;
            for (auto& [_, book] : books_) {
                if (book.hasOrder(OrderId(data->order_id))) {
                    book.tradeOrder(OrderId(data->order_id), Quantity(data->quantity));
                    found = true;
                    break;
                }
            }

            if (!found) {
                std::cerr << "Warning: Order ID " << data->order_id << " not found for trade" << std::endl;
            }

            std::cout << "Trade: " << data->order_id << std::endl;
            break;
        }

        case MSG_TYPE::TRADE_SUMMARY: {
            const trade_summary* data = reinterpret_cast<const trade_summary*>(buffer);

            // std::cout << "Trade summary: symbol=" << data->symbol 
            //               << ", aggressor=" << static_cast<int>(data->aggressor_side)
            //               << ", total quantity=" << data->total_quantity
            //               << ", last price=" << data->last_price << std::endl;
            
            // ONLY log trade summaries from the LIVE feed AFTER catching up
            if (!is_snapshot && caught_up_) {
                trades_file_ << seq_num << "," << seq_num << "," << data->symbol << ","
                            << static_cast<int>(data->aggressor_side) << ","
                            << data->total_quantity << "," << data->last_price << ","
                            << timestamp << "\n";
            }

            std::cout << "Trade Summary" << std::endl;
            break;
        }
        
        case MSG_TYPE::SNAPSHOT_INFO:
            // This should be handled in processPacket, not here
            std::cerr << "Warning: SNAPSHOT_INFO should not reach processMessage" << std::endl;
            break;
    }
    
    // Log BBO for snapshots - ONLY from LIVE feed after catching up
    if (!is_snapshot && caught_up_ && msg_type != MSG_TYPE::HEARTBEAT) {
        for (const auto& [symbol, book] : books_) {
            auto [bid_qty, bid_price, ask_qty, ask_price] = book.getBestBidAsk();
            
            snapshots_file_ << symbol.raw() << "," << seq_num << ","
                           << bid_qty.raw() << "," << bid_price.raw() << ","
                           << ask_qty.raw() << "," << ask_price.raw() << "\n";
        }
        
        // Flush periodically
        static int flush_counter = 0;
        if (++flush_counter % 10 == 0) {
            snapshots_file_.flush();
        }
    }
}

void MarketDataHandler::clearBooks() {
    books_.clear();
}