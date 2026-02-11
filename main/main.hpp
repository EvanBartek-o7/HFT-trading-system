#pragma once
#ifndef MAIN_HPP
#define MAIN_HPP

#include <unordered_map>
#include <cstdint>

class OrderBook;

void print_usage(const char* program_name);
void print_all_books(const std::unordered_map<uint32_t, OrderBook*>& books,
                     uint64_t msg_count,
                     uint64_t packet_count,
                     uint32_t seq_num);

#endif // MAIN_HPP