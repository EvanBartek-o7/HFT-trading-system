#ifndef ORDERBOOK_HPP
#define ORDERBOOK_HPP

#include <map>
#include <unordered_map>
#include <tuple>
#include <cstdint>
#include <cstddef>
#include <functional>
#include "plo.hpp"
#include "types.hpp"

// Side constants
constexpr int SIDE_BUY = 1;
constexpr int SIDE_SELL = 2;

class OrderBook {
public:
    explicit OrderBook(uint32_t symbol);
    
    void addOrder(uint64_t order_id, int side, uint32_t quantity, int32_t price);
    void deleteOrder(uint64_t order_id);
    void modifyOrder(uint64_t order_id, int side, uint32_t quantity, int32_t price);
    
    std::tuple<uint32_t, int32_t, uint32_t, int32_t> getBestBidAsk() const;
    void clear();
    std::size_t getTotalOrders() const;
    std::size_t getPriceLevels() const;
    
    uint32_t getSymbol() const { return symbol_; }
    const std::map<int32_t, PriceLevel, std::greater<int32_t>>& getBids() const { return bids_; }
    const std::map<int32_t, PriceLevel, std::less<int32_t>>& getAsks() const { return asks_; }

private:
    uint32_t symbol_;
    std::map<int32_t, PriceLevel, std::greater<int32_t>> bids_;  // descending price
    std::map<int32_t, PriceLevel, std::less<int32_t>> asks_;     // ascending price
    std::unordered_map<uint64_t, std::pair<int, int32_t>> order_locations_;  // order_id -> (side, price)
};

#endif // ORDERBOOK_HPP