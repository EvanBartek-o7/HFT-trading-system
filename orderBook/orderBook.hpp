#pragma once
#ifndef ORDERBOOK_HPP
#define ORDERBOOK_HPP

#include <queue>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cstdio>


#include "plo.hpp"
#include "dgram.hpp"

struct Order {
    uint64_t order_id;
    int32_t  price;
    uint32_t quantity;
    bool     is_bid;
};

class OrderBook {
public:
    // Comparators for heaps
    struct BidComparator {
        bool operator()(PriceLevel* a, PriceLevel* b) const {
            return a->price < b->price;  // Max-heap: highest price first
        }
    };

    struct AskComparator {
        bool operator()(PriceLevel* a, PriceLevel* b) const {
            return a->price > b->price;  // Min-heap: lowest price first
        }
    };

    // Data structures
    std::priority_queue<PriceLevel*, std::vector<PriceLevel*>, BidComparator> maxBidHeap;
    std::priority_queue<PriceLevel*, std::vector<PriceLevel*>, AskComparator> minAskHeap;
    std::unordered_map<uint64_t, Order> orderIdToOrderMap;
    std::unordered_map<int32_t, PriceLevel*> priceToPLOMap;

    // Constructor / Destructor
    OrderBook();
    ~OrderBook();

    // Main entry point - called by parser in main loop
    int handleDGram(const DGram& dgram);

    // Utility methods
    PriceLevel* getBestBid();
    PriceLevel* getBestAsk();
    int32_t getSpread();
    void printBook() const;
    void clear();

private:
    // Internal handlers for each message type
    int handleNewOrder(const DGram& dgram);
    int handleDeleteOrder(const DGram& dgram);
    int handleModifyOrder(const DGram& dgram);
    int handleTrade(const DGram& dgram);

    // Heap maintenance - removes empty/stale price levels from top
    void cleanBidHeap();
    void cleanAskHeap();

    // Helper to remove empty price level from book
    void removePriceLevel(int32_t price);
};

#endif // ORDERBOOK_HPP