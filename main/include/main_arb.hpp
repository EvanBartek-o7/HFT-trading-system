#pragma once
#ifndef MAIN_ARB_HPP
#define MAIN_ARB_HPP

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <ctime>
#include <cmath>
#include <cerrno>

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <array>
#include <algorithm>
#include <chrono>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

#include "types.hpp"
#include "dgram.hpp"
#include "orderBook.hpp"
#include "network.hpp"
#include "data_handler.hpp"
#include "update_position.hpp"
#include "track_exposure.hpp"
#include "track_PNL.hpp"
#include "oe_client.hpp"
#include "strategy_arb.hpp"
#include "risk_system_arb.hpp"

// ── Convenience: all 11 symbols the arb trades ───────────────────────────────
// Iterated in the main loop to dispatch market data updates.
static constexpr std::array<uint32_t, NUM_UNDERLYING + 1> ALL_SYMBOLS = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 12,   // 10 underlying dorms
    ETF_SYMBOL_ID                        // UNDY
};

#endif // MAIN_ARB_HPP