#include "main.hpp"

#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <fcntl.h>

#include <vector>
#include <unordered_map>
#include <cstdlib>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <iomanip>

#include "orderBook.hpp"
#include "mcast_parser.hpp"

// ============================================================================
// Debug Helper Functions
// ============================================================================

void print_hex_dump(const char* buf, std::size_t len) {
    std::cout << "Raw bytes (" << len << "): ";
    for (std::size_t i = 0; i < len && i < 64; ++i) {
        std::printf("%02x ", static_cast<unsigned char>(buf[i]));
    }
    if (len > 64) {
        std::cout << "...";
    }
    std::cout << std::endl;
}

const char* msg_type_to_string(MSG_TYPE type) {
    switch (type) {
        case MSG_TYPE::HEARTBEAT:     return "HEARTBEAT";
        case MSG_TYPE::NEW_ORDER:     return "NEW_ORDER";
        case MSG_TYPE::DELETE_ORDER:  return "DELETE_ORDER";
        case MSG_TYPE::MODIFY_ORDER:  return "MODIFY_ORDER";
        case MSG_TYPE::TRADE:         return "TRADE";
        case MSG_TYPE::TRADE_SUMMARY: return "TRADE_SUMMARY";
        case MSG_TYPE::SNAPSHOT_INFO: return "SNAPSHOT_INFO";
        default:                      return "UNKNOWN";
    }
}

const char* side_to_string(SIDE side) {
    switch (side) {
        case SIDE::BUY:  return "BUY";
        case SIDE::SELL: return "SELL";
        default:         return "UNKNOWN";
    }
}

void print_struct_sizes() {
    std::cout << "=== STRUCT SIZES ===" << std::endl;
    std::cout << "  sizeof(md_header):    " << sizeof(md_header) << std::endl;
    std::cout << "  sizeof(new_order):    " << sizeof(new_order) << std::endl;
    std::cout << "  sizeof(delete_order): " << sizeof(delete_order) << std::endl;
    std::cout << "  sizeof(modify_order): " << sizeof(modify_order) << std::endl;
    std::cout << "  sizeof(trade):        " << sizeof(trade) << std::endl;
    std::cout << "  sizeof(trade_summary):" << sizeof(trade_summary) << std::endl;
    std::cout << "  sizeof(snapshot_info):" << sizeof(snapshot_info) << std::endl;
    std::cout << "  Offsets in new_order:" << std::endl;
    std::cout << "    header:    0" << std::endl;
    std::cout << "    order_id:  " << offsetof(new_order, order_id) << std::endl;
    std::cout << "    symbol:    " << offsetof(new_order, symbol) << std::endl;
    std::cout << "    side:      " << offsetof(new_order, side) << std::endl;
    std::cout << "    quantity:  " << offsetof(new_order, quantity) << std::endl;
    std::cout << "    price:     " << offsetof(new_order, price) << std::endl;
    std::cout << "    flags:     " << offsetof(new_order, flags) << std::endl;
    std::cout << "====================" << std::endl;
}

void print_usage(const char* program_name) {
    std::cerr << "Usage: " << program_name << " [options] (<mcast_addr> <mcast_port>)+ <local_ip>" << std::endl;
    std::cerr << std::endl;
    std::cerr << "Options:" << std::endl;
    std::cerr << "  -v, --verbose    Enable verbose output (print every message)" << std::endl;
    std::cerr << "  -h, --help       Show this help message" << std::endl;
    std::cerr << std::endl;
    std::cerr << "Examples:" << std::endl;
    std::cerr << "  " << program_name << " 239.0.0.1 12345 192.168.1.100" << std::endl;
    std::cerr << "  " << program_name << " -v 239.0.0.1 12345 239.0.0.2 12346 192.168.1.100" << std::endl;
}

void print_all_books(const std::unordered_map<uint32_t, OrderBook*>& books, uint64_t msg_count, uint32_t seq_num) {
    std::cout << "\033[2J\033[H";  // Clear screen
    std::cout << "Messages: " << msg_count << " | Seq#: " << seq_num << " | Symbols: " << books.size() << std::endl;
    std::cout << std::string(60, '=') << std::endl;
    
    for (const auto& pair : books) {
        uint32_t symbol = pair.first;
        OrderBook* book = pair.second;
        
        std::cout << "\n>>> SYMBOL: " << symbol << " <<<" << std::endl;
        book->printBook();
    }
}

// ============================================================================
// Multicast Setup Functions
// ============================================================================

int create_mcast_socket(const char* mcast_ip, const char* mcast_port, const char* local_ip) {
    int mcast_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (mcast_fd < 0) {
        std::cerr << "Failed to create socket: " << strerror(errno) << std::endl;
        return -1;
    }

    int flags = fcntl(mcast_fd, F_GETFL, 0);
    if (flags < 0) {
        std::cerr << "Could not get flags: " << strerror(errno) << std::endl;
        close(mcast_fd);
        return -1;
    }

    if (fcntl(mcast_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        std::cerr << "Could not set socket to non-blocking: " << strerror(errno) << std::endl;
        close(mcast_fd);
        return -1;
    }

    int val = 1;
    if (setsockopt(mcast_fd, SOL_SOCKET, SO_REUSEPORT, &val, sizeof(int)) < 0) {
        std::cerr << "Failed to set SO_REUSEPORT: " << strerror(errno) << std::endl;
        close(mcast_fd);
        return -1;
    }

    struct sockaddr_in mcast_addr;
    std::memset(&mcast_addr, 0, sizeof(mcast_addr));
    mcast_addr.sin_family = AF_INET;
    mcast_addr.sin_addr.s_addr = inet_addr(mcast_ip);
    mcast_addr.sin_port = htons(std::atoi(mcast_port));

    if (bind(mcast_fd, (const sockaddr*)&mcast_addr, sizeof(mcast_addr)) < 0) {
        std::cerr << "Failed to bind mcast address: " << strerror(errno) << std::endl;
        close(mcast_fd);
        return -1;
    }

    struct ip_mreq mreq;
    mreq.imr_multiaddr.s_addr = inet_addr(mcast_ip);
    mreq.imr_interface.s_addr = inet_addr(local_ip);

    if (setsockopt(mcast_fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
        std::cerr << "Failed to join mcast group: " << strerror(errno) << std::endl;
        close(mcast_fd);
        return -1;
    }

    return mcast_fd;
}

int setup_epoll(const std::vector<int>& sockets) {
    int epoll_fd = epoll_create(128);
    if (epoll_fd < 0) {
        std::cerr << "Failed to create epoll: " << strerror(errno) << std::endl;
        return -1;
    }

    for (int sock : sockets) {
        epoll_event event;
        event.data.fd = sock;
        event.events = EPOLLIN;

        if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, sock, &event) < 0) {
            std::cerr << "epoll add failed: " << strerror(errno) << std::endl;
            close(epoll_fd);
            return -1;
        }
    }

    return epoll_fd;
}

void cleanup_sockets(std::vector<int>& sockets, int epoll_fd) {
    for (int sock : sockets) {
        close(sock);
    }
    sockets.clear();

    if (epoll_fd >= 0) {
        close(epoll_fd);
    }
}

void cleanup_books(std::unordered_map<uint32_t, OrderBook*>& books) {
    for (auto& pair : books) {
        delete pair.second;
    }
    books.clear();
}

OrderBook* get_or_create_book(std::unordered_map<uint32_t, OrderBook*>& books, uint32_t symbol) {
    auto it = books.find(symbol);
    if (it == books.end()) {
        OrderBook* new_book = new OrderBook();
        books[symbol] = new_book;
        return new_book;
    }
    return it->second;
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    // ------------------------------------------------------------------------
    // Parse command line arguments
    // ------------------------------------------------------------------------
    bool verbose = false;
    int arg_start = 1;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            verbose = true;
            arg_start = i + 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            arg_start = i;
            break;
        }
    }

    int remaining_args = argc - arg_start;
    if (remaining_args < 3 || remaining_args % 2 == 0) {
        print_usage(argv[0]);
        return 1;
    }

    const char* local_ip = argv[argc - 1];

    // ------------------------------------------------------------------------
    // Print struct layout for debugging (only in verbose mode)
    // ------------------------------------------------------------------------
    if (verbose) {
        print_struct_sizes();
        std::cout << std::endl;
    }

    // ------------------------------------------------------------------------
    // Instantiate classes
    // ------------------------------------------------------------------------
    std::unordered_map<uint32_t, OrderBook*> books;  // symbol -> OrderBook
    mcast_parser parser("", 0);

    // ------------------------------------------------------------------------
    // Setup multicast sockets
    // ------------------------------------------------------------------------
    std::vector<int> mcast_socks;

    for (int i = arg_start; i < argc - 1; i += 2) {
        const char* mcast_ip = argv[i];
        const char* mcast_port = argv[i + 1];

        std::cout << "Joining multicast group: " << mcast_ip << ":" << mcast_port << std::endl;

        int fd = create_mcast_socket(mcast_ip, mcast_port, local_ip);
        if (fd < 0) {
            cleanup_sockets(mcast_socks, -1);
            cleanup_books(books);
            return 1;
        }
        mcast_socks.push_back(fd);
    }

    // ------------------------------------------------------------------------
    // Setup epoll
    // ------------------------------------------------------------------------
    int epoll_fd = setup_epoll(mcast_socks);
    if (epoll_fd < 0) {
        cleanup_sockets(mcast_socks, -1);
        cleanup_books(books);
        return 1;
    }

    std::cout << "\nSystem initialized. Listening on " << mcast_socks.size() << " multicast group(s)." << std::endl;
    std::cout << "Mode: " << (verbose ? "VERBOSE" : "NORMAL") << std::endl;
    std::cout << "Waiting for data...\n" << std::endl;

    // ------------------------------------------------------------------------
    // Main loop
    // ------------------------------------------------------------------------
    char buf[1500];
    epoll_event events[16];
    bool running = true;
    uint64_t msg_count = 0;
    uint32_t last_seq_num = 0;

    while (running) {
        int nfds = epoll_wait(epoll_fd, events, 16, 0);

        if (nfds < 0) {
            if (errno != EINTR) {
                std::cerr << "epoll_wait error: " << strerror(errno) << std::endl;
                break;
            }
            continue;
        }

        for (int i = 0; i < nfds; ++i) {
            ssize_t bytes = read(events[i].data.fd, buf, sizeof(buf));

            if (bytes < 0) {
                if (errno != EAGAIN) {
                    std::cerr << "Error on read: " << strerror(errno) << std::endl;
                }
                continue;
            }

            if (bytes == 0) {
                continue;
            }

            msg_count++;

            // Parse message
            parser.parse_dgram(buf, static_cast<std::size_t>(bytes));
            last_seq_num = parser.header.seq_num;

            // Verbose: print raw bytes
            if (verbose) {
                std::cout << "\n########## MESSAGE #" << msg_count << " | SEQ#: " << last_seq_num << " ##########" << std::endl;
                print_hex_dump(buf, static_cast<std::size_t>(bytes));
            }

            // Handle based on message type
            int result = 0;
            uint32_t symbol = 0;
            OrderBook* book = nullptr;

            switch (parser.get_msg_type()) {
                case MSG_TYPE::NEW_ORDER:
                    symbol = parser.new_order_msg.symbol;
                    book = get_or_create_book(books, symbol);
                    
                    if (verbose) {
                        std::cout << "[" << msg_count << "] NEW_ORDER: "
                                  << "sym=" << symbol
                                  << " oid=" << parser.new_order_msg.order_id
                                  << " side=" << side_to_string(parser.new_order_msg.side)
                                  << " qty=" << parser.new_order_msg.quantity
                                  << " price=" << parser.new_order_msg.price
                                  << std::endl;
                    }
                    result = book->handleNewOrder(parser.new_order_msg);
                    break;

                case MSG_TYPE::DELETE_ORDER:
                    if (verbose) {
                        std::cout << "[" << msg_count << "] DELETE_ORDER: "
                                  << "oid=" << parser.delete_order_msg.order_id
                                  << std::endl;
                    }
                    // Find which book has this order
                    for (auto& pair : books) {
                        if (pair.second->orderIdToOrderMap.find(parser.delete_order_msg.order_id) != 
                            pair.second->orderIdToOrderMap.end()) {
                            result = pair.second->handleDeleteOrder(parser.delete_order_msg);
                            break;
                        }
                    }
                    break;

                case MSG_TYPE::MODIFY_ORDER:
                    if (verbose) {
                        std::cout << "[" << msg_count << "] MODIFY_ORDER: "
                                  << "oid=" << parser.modify_order_msg.order_id
                                  << " side=" << side_to_string(parser.modify_order_msg.side)
                                  << " qty=" << parser.modify_order_msg.quantity
                                  << " price=" << parser.modify_order_msg.price
                                  << std::endl;
                    }
                    // Find which book has this order
                    for (auto& pair : books) {
                        if (pair.second->orderIdToOrderMap.find(parser.modify_order_msg.order_id) != 
                            pair.second->orderIdToOrderMap.end()) {
                            result = pair.second->handleModifyOrder(parser.modify_order_msg);
                            break;
                        }
                    }
                    break;

                case MSG_TYPE::TRADE:
                    if (verbose) {
                        std::cout << "[" << msg_count << "] TRADE: "
                                  << "oid=" << parser.trade_msg.order_id
                                  << " qty=" << parser.trade_msg.quantity
                                  << " price=" << parser.trade_msg.price
                                  << std::endl;
                    }
                    // Find which book has this order
                    for (auto& pair : books) {
                        if (pair.second->orderIdToOrderMap.find(parser.trade_msg.order_id) != 
                            pair.second->orderIdToOrderMap.end()) {
                            result = pair.second->handleTrade(parser.trade_msg);
                            break;
                        }
                    }
                    break;

                case MSG_TYPE::HEARTBEAT:
                    if (verbose) {
                        std::cout << "[" << msg_count << "] HEARTBEAT" << std::endl;
                    }
                    break;

                case MSG_TYPE::TRADE_SUMMARY:
                    if (verbose) {
                        std::cout << "[" << msg_count << "] TRADE_SUMMARY: "
                                  << "sym=" << parser.trade_summary_msg.symbol
                                  << " side=" << side_to_string(parser.trade_summary_msg.aggressor_side)
                                  << " qty=" << parser.trade_summary_msg.total_quantity
                                  << " price=" << parser.trade_summary_msg.last_price
                                  << std::endl;
                    }
                    break;

                case MSG_TYPE::SNAPSHOT_INFO:
                    if (verbose) {
                        std::cout << "[" << msg_count << "] SNAPSHOT_INFO: "
                                  << "sym=" << parser.snapshot_info_msg.symbol
                                  << " bids=" << parser.snapshot_info_msg.bid_count
                                  << " asks=" << parser.snapshot_info_msg.ask_count
                                  << " last_seq=" << parser.snapshot_info_msg.last_md_seq_num
                                  << std::endl;
                    }
                    break;

                default:
                    if (verbose) {
                        std::cerr << "[" << msg_count << "] Unknown msg_type: " 
                                  << static_cast<int>(parser.get_msg_type()) << std::endl;
                    }
                    break;
            }

            // Print errors (always)
            if (result != 0) {
                std::cerr << "[" << msg_count << "] Error: " << result << std::endl;
            }

            // Print books
            if (verbose) {
                for (const auto& pair : books) {
                    std::cout << "\n>>> SYMBOL: " << pair.first << " <<<" << std::endl;
                    pair.second->printBook();
                }
                std::cout << "####################################\n" << std::endl;
            } else {
                print_all_books(books, msg_count, last_seq_num);
            }
        }
    }

    // ------------------------------------------------------------------------
    // Cleanup
    // ------------------------------------------------------------------------
    cleanup_sockets(mcast_socks, epoll_fd);
    cleanup_books(books);
    std::cout << "Shutdown complete." << std::endl;

    return 0;
}