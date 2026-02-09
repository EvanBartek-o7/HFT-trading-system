#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <fcntl.h>

#include <vector>
#include <cstdlib>
#include <iostream>
#include <cstdio>
#include <cstring>

#include "orderBook.hpp"
#include "mcast_parser.hpp"

// ============================================================================
// Multicast Setup Functions
// ============================================================================

int create_mcast_socket(const char* mcast_ip, const char* mcast_port, const char* local_ip) {
    // Create socket
    int mcast_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (mcast_fd < 0) {
        std::cerr << "Failed to create socket: " << strerror(errno) << std::endl;
        return -1;
    }

    // Set socket to non-blocking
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

    // Allow port reuse
    int val = 1;
    if (setsockopt(mcast_fd, SOL_SOCKET, SO_REUSEPORT, &val, sizeof(int)) < 0) {
        std::cerr << "Failed to set SO_REUSEPORT: " << strerror(errno) << std::endl;
        close(mcast_fd);
        return -1;
    }

    // Bind to the multicast group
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

    // Join multicast group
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

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    // ------------------------------------------------------------------------
    // Parse command line arguments
    // ------------------------------------------------------------------------
    if (argc < 4) {
        std::cerr << "Usage: " << argv[0] << " (<mcast_addr> <mcast_port>)+ <local_ip>" << std::endl;
        std::cerr << "Example: " << argv[0] << " 239.0.0.1 12345 239.0.0.2 12346 192.168.1.100" << std::endl;
        return 1;
    }

    const char* local_ip = argv[argc - 1];

    // ------------------------------------------------------------------------
    // Instantiate classes
    // ------------------------------------------------------------------------
    OrderBook book;
    mcast_parser parser("", 0);  // IP not needed for parsing

    // TODO: Instantiate model evaluator
    // TODO: Instantiate strategy engine
    // TODO: Instantiate risk manager

    // ------------------------------------------------------------------------
    // Setup multicast sockets
    // ------------------------------------------------------------------------
    std::vector<int> mcast_socks;

    for (int i = 1; i < argc - 1; i += 2) {
        const char* mcast_ip = argv[i];
        const char* mcast_port = argv[i + 1];

        std::cout << "Joining multicast group: " << mcast_ip << ":" << mcast_port << std::endl;

        int fd = create_mcast_socket(mcast_ip, mcast_port, local_ip);
        if (fd < 0) {
            cleanup_sockets(mcast_socks, -1);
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
        return 1;
    }

    std::cout << "System initialized. Listening on " << mcast_socks.size() << " multicast group(s)." << std::endl;

    // ------------------------------------------------------------------------
    // Main loop
    // ------------------------------------------------------------------------
    char buf[1500];
    epoll_event events[16];
    bool running = true;

    while (running) {
        // Wait for events (0 timeout = non-blocking)
        int nfds = epoll_wait(epoll_fd, events, 16, 0);

        if (nfds < 0) {
            if (errno != EINTR) {
                std::cerr << "epoll_wait error: " << strerror(errno) << std::endl;
                break;
            }
            continue;
        }

        for (int i = 0; i < nfds; ++i) {
            // ----------------------------------------------------------------
            // 1. Read from socket
            // ----------------------------------------------------------------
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

            // ----------------------------------------------------------------
            // 2. Parse message
            // ----------------------------------------------------------------
            parser.parse_dgram(buf, static_cast<std::size_t>(bytes));
            const DGram& dgram = parser.output_dgram;

            // ----------------------------------------------------------------
            // 3. Update order book
            // ----------------------------------------------------------------
            int result = book.handleDGram(dgram);
            if (result != 0) {
                // Log error but continue processing
                // std::cerr << "handleDGram error: " << result << std::endl;
            }

            // ----------------------------------------------------------------
            // 4. Evaluate models
            // ----------------------------------------------------------------
            // TODO: model.update(book);

            // ----------------------------------------------------------------
            // 5. Strategy
            // ----------------------------------------------------------------
            // TODO: Signal signal = strategy.evaluate(model);

            // ----------------------------------------------------------------
            // 6. Risk management
            // ----------------------------------------------------------------
            // TODO: if (risk.check(signal)) { execute(); }
        }
    }

    // ------------------------------------------------------------------------
    // Cleanup
    // ------------------------------------------------------------------------
    cleanup_sockets(mcast_socks, epoll_fd);
    std::cout << "Shutdown complete." << std::endl;

    return 0;
}