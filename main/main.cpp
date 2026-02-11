#include "main.hpp"

#include <vector>
#include <unordered_map>
#include <iostream>
#include <cstdio>
#include <cstring>

#include "orderBook.hpp"
#include "mcast_parser.hpp"
#include "network.hpp"

// ============================================================================
// Display
// ============================================================================

void print_usage(const char* program_name) {
    std::cerr << "Usage: " << program_name << " (<mcast_addr> <mcast_port>)+ <local_ip>" << std::endl;
    std::cerr << "Example: " << program_name << " 239.0.0.1 12345 239.0.0.2 12346 192.168.1.100" << std::endl;
}

void print_all_books(const std::unordered_map<uint32_t, OrderBook*>& books,
                     uint64_t msg_count,
                     uint64_t packet_count,
                     uint32_t seq_num) {
    std::cout << "\033[2J\033[H";  // Clear screen
    std::cout << "Packets: " << packet_count
              << " | Messages: " << msg_count
              << " | Seq#: " << seq_num
              << " | Symbols: " << books.size() << std::endl;
    std::cout << std::string(60, '=') << std::endl;

    for (const auto& pair : books) {
        std::cout << "\n>>> SYMBOL: " << pair.first << " <<<" << std::endl;
        pair.second->printBook();
    }
}

// ============================================================================
// Book Management
// ============================================================================

OrderBook* get_or_create_book(std::unordered_map<uint32_t, OrderBook*>& books, uint32_t symbol) {
    auto it = books.find(symbol);
    if (it == books.end()) {
        books[symbol] = new OrderBook();
        return books[symbol];
    }
    return it->second;
}

OrderBook* find_book_by_order(std::unordered_map<uint32_t, OrderBook*>& books, uint64_t order_id) {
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
// Message Processing
// ============================================================================

void process_message(const ParsedPacket& packet, std::unordered_map<uint32_t, OrderBook*>& books) {
    switch (packet.msg_type) {
        case MSG_TYPE::NEW_ORDER: {
            const auto& msg = std::get<new_order>(packet.message);

            // Check if message exists in an order book before processing
            OrderBook *checkBook = find_book_by_order(books, msg.order_id);
            if (checkBook) {
                break;
            }

            get_or_create_book(books, msg.symbol)->handleNewOrder(msg);
            break;
        }
        case MSG_TYPE::DELETE_ORDER: {
            const auto& msg = std::get<delete_order>(packet.message);
            if (auto* book = find_book_by_order(books, msg.order_id)) {
                book->handleDeleteOrder(msg);
            }
            break;
        }
        case MSG_TYPE::MODIFY_ORDER: {
            const auto& msg = std::get<modify_order>(packet.message);
            if (auto* book = find_book_by_order(books, msg.order_id)) {
                book->handleModifyOrder(msg);
            }
            break;
        }
        case MSG_TYPE::TRADE: {
            const auto& msg = std::get<trade>(packet.message);
            if (auto* book = find_book_by_order(books, msg.order_id)) {
                book->handleTrade(msg);
            }
            break;
        }
        default:
            break;
    }
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    // Validate arguments
    if (argc < 4 || (argc - 2) % 2 != 0) {
        print_usage(argv[0]);
        return 1;
    }

    const char* local_ip = argv[argc - 1];

    // Setup network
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

    // State
    std::unordered_map<uint32_t, OrderBook*> books;
    mcast_parser parser("", 0);

    uint64_t msg_count = 0;
    uint64_t packet_count = 0;
    uint64_t packet_count_snap = 0;
    uint32_t last_seq = 0;

    std::cout << "Processing Feed..." << std::endl;

    // Main Loop
    char buf_live[1500];
    char buf_snap[1500];

    int live_socket = network.getSocket(0);   // First socket added (live)
    int snap_socket = network.getSocket(1);   // Second socket added (snapshot)

    while (true) {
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
            // std::cout << "Received live packet (" << bytes << " bytes)" << std::endl;
            packet_count++;

            auto messages = parser.parse_packet(buf_live, static_cast<std::size_t>(bytes));

            for (const auto& packet : messages) {
                msg_count++;
                last_seq = packet.seq_num;
                process_message(packet, books);
            }

            print_all_books(books, msg_count, packet_count, last_seq);
            
        } else if (which_socket == snap_socket) {
            // Copy to snapshot buffer
            memcpy(buf_snap, buf_live, bytes);
            // std::cout << "Received snapshot packet (" << bytes << " bytes)" << std::endl;
            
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
                process_message(packet, books);
            }

            print_all_books(books, msg_count, packet_count, last_seq);
        }
    }

    cleanup_books(books);
    return 0;
}