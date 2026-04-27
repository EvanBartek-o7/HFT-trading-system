#pragma once
#ifndef MAIN_HPP
#define MAIN_HPP

#include <unordered_map>
#include <cstdint>
#include <iostream>
#include <iomanip>
#include <csignal>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <thread>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>

#include "network.hpp"
#include "data_handler.hpp"
#include "fileWriter.hpp"
#include "types.hpp"

#include "oe_client.hpp"
#include "risk_system.hpp"
#include "evaluation.hpp"
#include "strategy.hpp"

void signalHandler(int);
void displayOrderBook(const OrderBook& book, Symbol symbol);
std::pair<int32_t, int32_t> fetchServerPositions();

//class OrderBook;

// void print_usage(const char* program_name);
// void print_all_books(const std::unordered_map<uint32_t, OrderBook*>& books,
//                      uint64_t msg_count,
//                      uint64_t packet_count,
//                      uint32_t seq_num);

#endif // MAIN_HPP