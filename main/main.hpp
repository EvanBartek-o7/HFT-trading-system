#pragma once
#ifndef MAIN_HPP
#define MAIN_HPP

#include <vector>
#include <unordered_map>
#include <cstddef>
#include <cstdint>

class OrderBook;

int create_mcast_socket(const char* mcast_ip, const char* mcast_port, const char* local_ip);
int setup_epoll(const std::vector<int>& sockets);
void cleanup_sockets(std::vector<int>& sockets, int epoll_fd);
void cleanup_books(std::unordered_map<uint32_t, OrderBook*>& books);
OrderBook* get_or_create_book(std::unordered_map<uint32_t, OrderBook*>& books, uint32_t symbol);

#endif // MAIN_HPP