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
#include "dgram.hpp"

class OrderBook {
public:
    explicit OrderBook(Symbol symbol);
    
    void addOrder(OrderId order_id, SIDE side, Quantity quantity, Price price);
    void deleteOrder(OrderId order_id);
    void modifyOrder(OrderId order_id, SIDE side, Quantity quantity, Price price);
    
    std::tuple<Quantity, Price, Quantity, Price> getBestBidAsk() const;
    void clear();
    std::size_t getTotalOrders() const;
    std::size_t getPriceLevels() const;
    
    Symbol getSymbol() const { return symbol_; }
    const std::map<Price, PriceLevel, std::greater<Price>>& getBids() const { return bids_; }
    const std::map<Price, PriceLevel, std::less<Price>>& getAsks() const { return asks_; }

private:
    Symbol symbol_;
    std::map<Price, PriceLevel, std::greater<Price>> bids_;  // descending price
    std::map<Price, PriceLevel, std::less<Price>> asks_;     // ascending price
    std::unordered_map<OrderId, std::pair<SIDE, Price>> order_locations_;  // order_id -> (side, price)
};

#endif // ORDERBOOK_HPP