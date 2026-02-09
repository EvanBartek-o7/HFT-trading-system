#pragma once
#ifndef MAIN_HPP
#define MAIN_HPP

#include <vector>
#include <cstddef>

// ============================================================================
// Multicast Setup Functions
// ============================================================================

/**
 * Creates and configures a multicast socket.
 * 
 * @param mcast_ip   Multicast group IP address (e.g., "239.0.0.1")
 * @param mcast_port Multicast port number as string (e.g., "12345")
 * @param local_ip   Local interface IP address to bind to
 * @return           Socket file descriptor on success, -1 on failure
 */
int create_mcast_socket(const char* mcast_ip, const char* mcast_port, const char* local_ip);

/**
 * Sets up epoll instance and registers sockets for EPOLLIN events.
 * 
 * @param sockets Vector of socket file descriptors to monitor
 * @return        Epoll file descriptor on success, -1 on failure
 */
int setup_epoll(const std::vector<int>& sockets);

/**
 * Closes all sockets and the epoll file descriptor.
 * 
 * @param sockets  Vector of socket file descriptors to close (will be cleared)
 * @param epoll_fd Epoll file descriptor to close (-1 to skip)
 */
void cleanup_sockets(std::vector<int>& sockets, int epoll_fd);

#endif // MAIN_HPP