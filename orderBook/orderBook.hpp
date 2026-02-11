#pragma once
#ifndef ORDERBOOK_HPP
#define ORDERBOOK_HPP

#include <queue>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "../classes/plo.hpp"
#include "../classes/dgram.hpp"

// Error codes
constexpr int OB_SUCCESS = 0;
constexpr int OB_ERR_ORDER_NOT_FOUND = 1;
constexpr int OB_ERR_PRICE_LEVEL_NOT_FOUND = 2;
constexpr int OB_ERR_UNKNOWN_MSG_TYPE = -1;
constexpr int OB_ERR_INVALID_SIDE = -2;
constexpr int OB_ERR_DUPLICATE_ORDER = -3;

struct Order {
    uint64_t order_id;
    uint32_t symbol;
    int32_t  price;
    uint32_t quantity;
    bool     is_bid;
    bool     is_deleted = false;  // Track if order was deleted
};

class OrderBook {
public:
    struct BidComparator {
        bool operator()(PriceLevel* a, PriceLevel* b) const {
            return a->price < b->price;
        }
    };

    struct AskComparator {
        bool operator()(PriceLevel* a, PriceLevel* b) const {
            return a->price > b->price;
        }
    };

    std::priority_queue<PriceLevel*, std::vector<PriceLevel*>, BidComparator> maxBidHeap;
    std::priority_queue<PriceLevel*, std::vector<PriceLevel*>, AskComparator> minAskHeap;
    std::unordered_map<uint64_t, Order> orderIdToOrderMap;
    std::unordered_map<int32_t, PriceLevel*> priceToPLOMap;

    OrderBook();
    ~OrderBook();

    // Handlers for each message type
    int handleNewOrder(const new_order& msg);
    int handleDeleteOrder(const delete_order& msg);
    int handleModifyOrder(const modify_order& msg);
    int handleTrade(const trade& msg);

    PriceLevel* getBestBid();
    PriceLevel* getBestAsk();
    int32_t getSpread();
    void printBook() const;
    void clear();

private:
    void cleanBidHeap();
    void cleanAskHeap();
    void removePriceLevel(int32_t price);
};

#endif // ORDERBOOK_HPP