#include "data_handler.hpp"
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cstring>

MarketDataHandler::MarketDataHandler(const std::string& snapshots_file, const std::string& trades_file)
    : last_live_seq_num_(0), caught_up_(false),
      caught_up_printed_(false), packet_count_(0), message_count_(0),
      snapshots_file_(snapshots_file), trades_file_(trades_file) {

    if (!snapshots_file_.is_open()) {
        throw std::runtime_error("Cannot open snapshots file: " + snapshots_file);
    }
    snapshots_file_ << "SeqNum,OrderID,Symbol,SeqNum,BidQty,BidPrice,AskQty,AskPrice\n";
    snapshots_file_.flush();

    if (!trades_file_.is_open()) {
        throw std::runtime_error("Cannot open trades file: " + trades_file);
    }
    trades_file_ << "SeqNum,Symbol,AggressorSide,TradeQty,TradePrice,Timestamp\n";
    trades_file_.flush();
    
    std::cout << "CSV files initialized: " << snapshots_file << ", " << trades_file << std::endl;
}

MarketDataHandler::~MarketDataHandler() {
    if (snapshots_file_.is_open()) snapshots_file_.close();
    if (trades_file_.is_open()) trades_file_.close();
}

void MarketDataHandler::processSnapshot(const char* buffer, std::size_t length) {
    std::size_t offset = 0;
    bool has_orders = false;

    while (offset < length) {
        if (offset + sizeof(md_header) > length) break;

        const md_header* hdr = reinterpret_cast<const md_header*>(buffer + offset);

        if (hdr->msg_type == MSG_TYPE::SNAPSHOT_INFO) {
            if (offset + sizeof(snapshot_info) > length) break;

            const snapshot_info* snap_info = reinterpret_cast<const snapshot_info*>(buffer + offset);
            last_snapshot_seq_ = SeqNum(snap_info->last_md_seq_num);

            std::cout << "Snapshot info: symbol=" << snap_info->symbol
                      << ", bids="       << snap_info->bid_count
                      << ", asks="       << snap_info->ask_count
                      << ", target_seq=" << snap_info->last_md_seq_num << std::endl;

            first_snap_processed = true;
            offset += sizeof(snapshot_info);
        }
        else if (hdr->msg_type == MSG_TYPE::NEW_ORDER) {
            if (offset == 0) {
                std::cerr << "[WARN] Snapshot: SNAPSHOT_INFO not at start, dropping packet\n";
                break;
            }
            if (offset + sizeof(new_order) > length) break;

            const new_order* data = reinterpret_cast<const new_order*>(buffer + offset);

            auto it = books_.find(Symbol(data->symbol));
            if (it == books_.end()) {
                it = books_.emplace(Symbol(data->symbol), OrderBook(Symbol(data->symbol))).first;
            }
            it->second.addOrder(OrderId(data->order_id), data->side,
                                Quantity(data->quantity), Price(data->price));

            has_orders = true;
            offset += sizeof(new_order);
        }
        else {
            std::cerr << "[WARN] Snapshot: unexpected msg_type="
                      << static_cast<int>(hdr->msg_type) << ", dropping remainder\n";
            break;
        }
    }

    // Only mark caught up once we've seen a full snapshot packet with orders
    if (first_snap_processed && has_orders) {
        caught_up_ = true;
        std::cout << "Caught up at snapshot seq=" << last_snapshot_seq_ << "\n";
    }
}

void MarketDataHandler::processLive(const char* buffer, std::size_t length) {
    int num_packets = 0;
    std::size_t offset = 0;
    OrderId order_id; // Only for printing purposes
    
    // Loop through each message and process them into order book
    while (offset < length) {
        const md_header* hdr = reinterpret_cast<const md_header*>(buffer + offset);

        std::cout << "got seq" << hdr->seq_num.raw() << std::endl; 
        switch (hdr->msg_type) {
            case MSG_TYPE::HEARTBEAT:
                // Nothing to do
                offset += hdr->length;
                break;
                
            case MSG_TYPE::NEW_ORDER: {
                const new_order* data = reinterpret_cast<const new_order*>(buffer + offset);
                
                auto it = books_.find(Symbol(data->symbol));
                if (it == books_.end()) {
                    it = books_.emplace(Symbol(data->symbol), OrderBook(Symbol(data->symbol))).first;
                }
                
                // Check if order already exists before adding
                if (!it->second.hasOrder(OrderId(data->order_id))) {
                    it->second.addOrder(OrderId(data->order_id), data->side, 
                                       Quantity(data->quantity), Price(data->price));
                    std::cout << "New Order: " << data->order_id << std::endl;
                } else {
                    std::cout << "Skipping duplicate order: " << data->order_id << std::endl;
                }

                order_id = data->order_id;
                offset += hdr->length;
                num_packets++;
                break;
            }
            
            case MSG_TYPE::DELETE_ORDER: {
                const delete_order* data = reinterpret_cast<const delete_order*>(buffer + offset);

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
                order_id = data->order_id;
                offset += hdr->length;
                num_packets++;
                break;
            }
            
            case MSG_TYPE::MODIFY_ORDER: {
                const modify_order* data = reinterpret_cast<const modify_order*>(buffer + offset);
                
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
                order_id = data->order_id;
                offset += sizeof(modify_order);
                num_packets++;
                break;
            }

            case MSG_TYPE::TRADE: {
                const trade* data = reinterpret_cast<const trade*>(buffer + offset);
                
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
                order_id = data->order_id;
                offset += hdr->length;
                num_packets++;
                break;
            }

            case MSG_TYPE::TRADE_SUMMARY: {
                const trade_summary* data = reinterpret_cast<const trade_summary*>(buffer + offset);
                
                trades_file_ << hdr->seq_num << "," << data->symbol << ","
                            << static_cast<int>(data->aggressor_side) << ","
                            << data->total_quantity << "," << data->last_price << ","
                            << hdr->timestamp << "\n";

                std::cout << "Trade Summary" << std::endl;
                offset += hdr->length;
                num_packets++;

                trades_file_ << hdr->seq_num << ","
                 << data->symbol << ","
                 << static_cast<int>(data->aggressor_side) << ","
                 << data->total_quantity << ","
                 << data->last_price << ","
                 << hdr->timestamp << "\n";
                trades_file_.flush();
                break;
            }
            
            case MSG_TYPE::SNAPSHOT_INFO:
                // This should be handled in processPacket, not here
                std::cerr << "Warning: SNAPSHOT_INFO should not reach processMessage" << std::endl;
                break;
        }

        // Write top-of-book snapshot to CSV and print to console for each symbol
        for (const auto& [symbol, book] : books_) {
            const auto& bids = book.getBids();
            const auto& asks = book.getAsks();

            // Best bid = highest bid = first entry (descending map)
            // Best ask = lowest ask = first entry (ascending map)
            Price    bid_price = bids.empty() ? Price(0) : bids.begin()->first;
            Quantity bid_qty   = bids.empty() ? Quantity(0) : bids.begin()->second.total_quantity;
            Price    ask_price = asks.empty() ? Price(0) : asks.begin()->first;
            Quantity ask_qty   = asks.empty() ? Quantity(0) : asks.begin()->second.total_quantity;

            if (order_id.raw() != 0) {
                snapshots_file_ << hdr->seq_num << ","
                                << order_id.raw() << ","
                                << symbol << ","
                                << bid_qty   << ","
                                << bid_price << ","
                                << ask_qty   << ","
                                << ask_price << "\n";

                // std::cout << "[OrderBook] " << symbol
                //         << " | Bid: " << bid_qty << " @ " << bid_price
                //         << " | Ask: " << ask_qty << " @ " << ask_price << "\n";
            }
        }
        snapshots_file_.flush();
    }
}