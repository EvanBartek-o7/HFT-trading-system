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

    for (int i = 1; i < argc - 1; i += 2) {
        if (!network.addMulticast(argv[i], argv[i + 1], local_ip)) {
            return 1;
        }
        std::cout << "Joined: " << argv[i] << ":" << argv[i + 1] << std::endl;
    }

    if (!network.setupEpoll()) {
        return 1;
    }

    std::cout << "Listening on " << network.groupCount() << " multicast group(s)...\n" << std::endl;

    // State
    std::unordered_map<uint32_t, OrderBook*> books;
    mcast_parser parser("", 0);

    char buf[1500];
    uint64_t msg_count = 0;
    uint64_t packet_count = 0;
    uint32_t last_seq = 0;

    // Main loop
    while (true) {
        ssize_t bytes = network.poll(buf, sizeof(buf));

        if (bytes < 0) {
            break;  // Error
        }

        if (bytes == 0) {
            continue;  // No data
        }

        packet_count++;

        auto messages = parser.parse_packet(buf, static_cast<std::size_t>(bytes));

        for (const auto& packet : messages) {
            msg_count++;
            last_seq = packet.seq_num;
            process_message(packet, books);
        }

        print_all_books(books, msg_count, packet_count, last_seq);
    }

    cleanup_books(books);
    return 0;
}