#pragma once
#ifndef NETWORK_HPP
#define NETWORK_HPP

#include <vector>
#include <string>
#include <cstddef>

class NetworkManager {
public:
    NetworkManager();
    ~NetworkManager();

    // Add a multicast group to listen on
    bool addMulticast(const char* mcast_ip, const char* mcast_port, const char* local_ip);

    // Setup epoll after all multicast groups added
    bool setupEpoll();

    // Poll for data, returns number of bytes read into buf, 0 if no data, -1 on error
    ssize_t poll(char* buf, std::size_t max_len);

    // Get number of multicast groups
    std::size_t groupCount() const { return sockets_.size(); }

    // Cleanup all resources
    void cleanup();

private:
    std::vector<int> sockets_;
    int epoll_fd_;
    bool epoll_ready_;
};

#endif // NETWORK_HPP