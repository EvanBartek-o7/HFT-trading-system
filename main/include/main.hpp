#pragma once
#ifndef MAIN_HPP
#define MAIN_HPP

#include <unordered_map>
#include <map>
#include <memory>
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

struct SymbolInfo {
    uint32_t    id;
    std::string ticker;
};

void signalHandler(int);
void displayOrderBook(const OrderBook& book, Symbol symbol);

// Fetch the exchange's symbol list. Returns id+ticker for each non-ETF symbol.
// Falls back to an empty vector on failure (caller should handle).
std::vector<SymbolInfo> fetchSymbols();

// Fetch server-side net positions for all known symbols (keyed by symbol id).
// Only symbols with a non-zero position are included in the returned map.
std::map<uint32_t, int32_t> fetchServerPositions(const std::vector<SymbolInfo>& syms);

//class OrderBook;

// void print_usage(const char* program_name);
// void print_all_books(const std::unordered_map<uint32_t, OrderBook*>& books,
//                      uint64_t msg_count,
//                      uint64_t packet_count,
//                      uint32_t seq_num);

#endif // MAIN_HPP