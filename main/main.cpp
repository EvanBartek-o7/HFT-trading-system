#include "main.hpp"

#include <vector>
#include <unordered_map>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <filesystem>   
#include <string>      


#include "orderBook.hpp"
#include "mcast_parser.hpp"
#include "network.hpp"
#include "fileWriter.hpp"

// ============================================================================
// Globals
// ============================================================================

static volatile bool g_running = true;

void signal_handler(int) {
    g_running = false;
}

// ============================================================================
// Display
// ============================================================================

void print_usage(const char* program_name) {
    std::cerr << "Usage: " << program_name
              << " (<mcast_addr> <mcast_port>)+ <local_ip>\n";
}

void print_all_books(const std::unordered_map<uint32_t, OrderBook*>& books,
                     uint64_t msg_count,
                     uint64_t packet_count,
                     uint32_t seq_num) {
    std::cout << "\033[2J\033[H";
    std::cout << "Packets: " << packet_count
              << " | Messages: " << msg_count
              << " | Seq#: " << seq_num
              << " | Symbols: " << books.size() << "\n";
    std::cout << std::string(60, '=') << "\n";

    for (const auto& pair : books) {
        std::cout << "\n>>> SYMBOL: " << pair.first << " <<<\n";
        pair.second->printBook();
    }
}

// ============================================================================
// Book helpers
// ============================================================================

OrderBook* get_or_create_book(std::unordered_map<uint32_t, OrderBook*>& books,
                             uint32_t symbol) {
    auto it = books.find(symbol);
    if (it == books.end()) {
        books[symbol] = new OrderBook();
        return books[symbol];
    }
    return it->second;
}

OrderBook* find_book_by_order(std::unordered_map<uint32_t, OrderBook*>& books,
                             uint64_t order_id) {
    for (auto& pair : books) {
        if (pair.second->orderIdToOrderMap.count(order_id)) {
            return pair.second;
        }
    }
    return nullptr;
}

void cleanup_books(std::unordered_map<uint32_t, OrderBook*>& books) {
    for (auto& pair : books) {
        delete pair.second;
    }
    books.clear();
}

// ============================================================================
// Message processing
// ============================================================================

void process_message(const ParsedPacket& packet,
                     std::unordered_map<uint32_t, OrderBook*>& books,
                     FileWriter* file_writer,
                     TradeWriter* trade_writer) {
    uint32_t seq_num = packet.seq_num;
    uint32_t symbol = 0;
    OrderBook* book = nullptr;

    switch (packet.msg_type) {
        case MSG_TYPE::NEW_ORDER: {
            const auto& msg = std::get<new_order>(packet.message);
            symbol = msg.symbol;
            book = get_or_create_book(books, symbol);
            book->handleNewOrder(msg);
            break;
        }
        case MSG_TYPE::DELETE_ORDER: {
            const auto& msg = std::get<delete_order>(packet.message);
            book = find_book_by_order(books, msg.order_id);
            if (book) {
                symbol = book->orderIdToOrderMap[msg.order_id].symbol;
                book->handleDeleteOrder(msg);
            }
            break;
        }
        case MSG_TYPE::MODIFY_ORDER: {
            const auto& msg = std::get<modify_order>(packet.message);
            book = find_book_by_order(books, msg.order_id);
            if (book) {
                symbol = book->orderIdToOrderMap[msg.order_id].symbol;
                book->handleModifyOrder(msg);
            }
            break;
        }
        case MSG_TYPE::TRADE: {
            const auto& msg = std::get<trade>(packet.message);
            book = find_book_by_order(books, msg.order_id);
            if (book) {
                symbol = book->orderIdToOrderMap[msg.order_id].symbol;
                
                // Determine aggressor side from the resting order
                // If resting order is a buy, aggressor is a sell (and vice versa)
                char aggressor_side = 'U';  // Unknown by default
                auto order_it = book->orderIdToOrderMap.find(msg.order_id);
                if (order_it != book->orderIdToOrderMap.end()) {
                    // Resting order side: if it's a bid (buy), aggressor sold into it
                    aggressor_side = order_it->second.is_bid ? 'S' : 'B';
                }
                
                // Write trade record before processing (in case order gets removed)
                if (trade_writer) {
                    TradeRecord trade_rec;
                    trade_rec.seq_num        = seq_num;
                    trade_rec.order_id       = msg.order_id;
                    trade_rec.symbol         = symbol;
                    trade_rec.aggressor_side = aggressor_side;
                    trade_rec.trade_qty      = msg.quantity;
                    trade_rec.trade_price    = msg.price;
                    trade_rec.timestamp      = msg.header.timestamp;
                    
                    trade_writer->write(trade_rec);
                }
                
                book->handleTrade(msg);
            }
            break;
        }
        default:
            return;
    }

    // Always write snapshot to file
    if (file_writer && book && symbol != 0) {
        FileWriterRecord rec;
        rec.symbol  = symbol;
        rec.seq_num = seq_num;

        PriceLevel* bid = book->getBestBid();
        PriceLevel* ask = book->getBestAsk();

        rec.bid_price = bid ? bid->price : 0;
        rec.bid_qty   = bid ? bid->total_qty : 0;
        rec.ask_price = ask ? ask->price : 0;
        rec.ask_qty   = ask ? ask->total_qty : 0;

        // No QueryEngine, cumulative volume set to 0
        rec.cumulative_volume = 0;

        file_writer->write(rec);
    }
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }

    const char* local_ip = argv[argc - 1];
    std::signal(SIGINT, signal_handler);

    NetworkManager network;
    for (int i = 1; i < argc - 1; i += 2) {
        network.addMulticast(argv[i], argv[i + 1], local_ip);
    }
    network.setupEpoll();

    std::unordered_map<uint32_t, OrderBook*> books;
    mcast_parser parser("", 0);

    // Setup snapshot file
    std::filesystem::path snapshot_path("./query/data/snapshots.csv");
    if (std::filesystem::exists(snapshot_path)) {
        std::filesystem::remove(snapshot_path); 
    }
    FileWriter file_writer(snapshot_path.string());

    // Setup trade file
    std::filesystem::path trade_path("./query/data/trades.csv");
    if (std::filesystem::exists(trade_path)) {
        std::filesystem::remove(trade_path);
    }
    TradeWriter trade_writer(trade_path.string());

    char buf[1500];
    uint64_t msg_count = 0;
    uint64_t packet_count = 0;
    uint32_t last_seq = 0;
    uint64_t last_flush_count = 0;
    constexpr uint64_t FLUSH_INTERVAL = 100;  // Flush every 100 messages

    while (g_running) {
        ssize_t bytes = network.poll(buf, sizeof(buf));
        if (bytes <= 0) continue;

        packet_count++;
        auto messages = parser.parse_packet(buf, static_cast<size_t>(bytes));

        for (const auto& packet : messages) {
            msg_count++;
            last_seq = packet.seq_num;
            process_message(packet, books, &file_writer, &trade_writer);
        }

        // Periodic flush to ensure data is written to disk
        if (msg_count - last_flush_count >= FLUSH_INTERVAL) {
            file_writer.flush();
            trade_writer.flush();
            last_flush_count = msg_count;
        }
    }

    std::cout << "\nStopped. Packets: " << packet_count
              << ", Messages: " << msg_count
              << ", Last seq: " << last_seq << "\n";

    cleanup_books(books);
    return 0;
}