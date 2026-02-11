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

            // Check if message exists in an order book before processing
            OrderBook *checkBook = find_book_by_order(books, msg.order_id);
            if (checkBook) {
                break;
            }

            book = get_or_create_book(books, msg.symbol);
            book->handleNewOrder(msg);
            symbol = msg.symbol;  // Set symbol so file writing works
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

    //./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

    // Assuming argc should be at least 6: program_name, live_ip, live_port, snapshot_ip, snapshot_port, local_interface
    if (argc < 6) {
        std::cerr << "Usage: " << argv[0] << " <LIVE_MCAST_IP> <LIVE_MCAST_PORT> <SNAPSHOT_MCAST_IP> <SNAPSHOT_MCAST_PORT> <LOCAL_INTERFACE>" << std::endl;
        return 1;
    }

    // Live network (first multicast group)
    if (!network.addMulticast(argv[1], argv[2], local_ip)) {
        std::cerr << "Failed to add live multicast group" << std::endl;
        return 1;
    }
    std::cout << "Live network joined: " << argv[1] << ":" << argv[2] << std::endl;

    // Snapshot network (second multicast group)
    if (!network.addMulticast(argv[3], argv[4], local_ip)) {
        std::cerr << "Failed to add snapshot multicast group" << std::endl;
        return 1;
    }
    std::cout << "Snapshot network joined: " << argv[3] << ":" << argv[4] << std::endl;

    if (!network.setupEpoll()) {
        std::cerr << "Failed to setup epoll for network" << std::endl;
        return 1;
    }

    std::cout << "Listening on " << network.groupCount() << " group(s)...\n" << std::endl;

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

    uint64_t msg_count = 0;
    uint64_t packet_count = 0;
    uint64_t packet_count_snap = 0;
    uint32_t last_seq = 0;
    uint64_t last_flush_count = 0;
    constexpr uint64_t FLUSH_INTERVAL = 100;  // Flush every 100 messages

    std::cout << "Processing Feed..." << std::endl;

    // Main Loop
    char buf_live[1500];
    char buf_snap[1500];

    int live_socket = network.getSocket(0);   // First socket added (live)
    int snap_socket = network.getSocket(1);   // Second socket added (snapshot)

    while (g_running) {
        int which_socket = -1;
        
        // Poll returns which socket has data
        ssize_t bytes = network.poll(buf_live, sizeof(buf_live), which_socket);

        if (bytes < 0) {
            break;
        }

        if (bytes == 0) {
            continue;
        }

        // Determine which buffer to use based on socket
        if (which_socket == live_socket) {
            std::cout << "Received live packet (" << bytes << " bytes)" << std::endl;
            packet_count++;

            auto messages = parser.parse_packet(buf_live, static_cast<std::size_t>(bytes));

            for (const auto& packet : messages) {
                msg_count++;
                last_seq = packet.seq_num;
                process_message(packet, books, &file_writer, &trade_writer);
            }

            print_all_books(books, msg_count, packet_count, last_seq);
            
        } else if (which_socket == snap_socket) {
            // Copy to snapshot buffer
            memcpy(buf_snap, buf_live, bytes);
            std::cout << "Received snapshot packet (" << bytes << " bytes)" << std::endl;
            
            packet_count_snap++;

            // Process snapshot packet (NOT parse_packet!)
            auto messages = parser.parse_snapshot_packet(buf_snap, static_cast<std::size_t>(bytes));

            // If still processing snapshot, keep reading MORE packets from network
            while (parser._is_processing_snap) {
                bytes = network.poll(buf_snap, sizeof(buf_snap), which_socket);
                
                if (bytes <= 0 || which_socket != snap_socket) {
                    break;  // No more snapshot data or got live data
                }
                
                packet_count_snap++;
                // Parse and accumulate more snapshot messages
                messages = parser.parse_snapshot_packet(buf_snap, static_cast<std::size_t>(bytes));
            }

            // Process all accumulated snapshot messages
            for (const auto& packet : messages) {
                msg_count++;
                last_seq = packet.seq_num;
                process_message(packet, books, &file_writer, &trade_writer);
            }

            print_all_books(books, msg_count, packet_count, last_seq);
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