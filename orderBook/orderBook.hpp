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
#include "types.hpp"

// Error codes
constexpr int OB_SUCCESS = 0;
constexpr int OB_ERR_ORDER_NOT_FOUND = 1;
constexpr int OB_ERR_PRICE_LEVEL_NOT_FOUND = 2;
constexpr int OB_ERR_UNKNOWN_MSG_TYPE = -1;
constexpr int OB_ERR_INVALID_SIDE = -2;
constexpr int OB_ERR_DUPLICATE_ORDER = -3;

struct Order {
    OrderId  order_id;
    Symbol   symbol;
    Price    price;
    Quantity quantity;
    bool     is_bid;
    bool     is_deleted = false;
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
    std::unordered_map<OrderId, Order> orderIdToOrderMap;
    std::unordered_map<Price, PriceLevel*> priceToPLOMap;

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
    void removePriceLevel(Price price);
};

#endif // ORDERBOOK_HPP