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

    // New method that returns both bytes and socket fd
    ssize_t poll(char* buf, std::size_t max_len, int& out_fd);
    
    int getSocket(size_t index) const {
        if (index < sockets_.size()) {
            return sockets_[index];
        }
        return -1;
    }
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