#include "orderBook.hpp"
#include <algorithm>
#include <stdexcept>

OrderBook::OrderBook(uint32_t symbol) : symbol_(symbol) {}

void OrderBook::addOrder(uint64_t order_id, int side, uint32_t quantity, int32_t price) {
    if (quantity == 0) {
        throw std::invalid_argument("Invalid quantity: 0");
    }
    
    // Check if order already exists - should not happen for new orders
    if (order_locations_.find(order_id) != order_locations_.end()) {
        // Order exists, ignore
        //modifyOrder(order_id, side, quantity, price);
        return;
    }
    
    order_locations_[order_id] = std::make_pair(side, price);
    
    if (side == SIDE_BUY) {
        auto it = bids_.find(price);
        if (it == bids_.end()) {
            it = bids_.emplace(price, PriceLevel(price)).first;
        }
        it->second.addOrder(order_id, quantity);
    } else {
        auto it = asks_.find(price);
        if (it == asks_.end()) {
            it = asks_.emplace(price, PriceLevel(price)).first;
        }
        it->second.addOrder(order_id, quantity);
    }
}

void OrderBook::deleteOrder(uint64_t order_id) {
    auto loc_it = order_locations_.find(order_id);
    if (loc_it == order_locations_.end()) {
        // Order doesn't exist, ignore
        //throw std::invalid_argument("Delete: Order ID not found");
        return;
    }
    
    int side = loc_it->second.first;
    int32_t price = loc_it->second.second;
    
    if (side == SIDE_BUY) {
        auto book_it = bids_.find(price);
        if (book_it != bids_.end()) {
            book_it->second.removeOrder(order_id);
            if (book_it->second.getOrderCount() == 0) {
                bids_.erase(book_it);
            }
        }
    } else {
        auto book_it = asks_.find(price);
        if (book_it != asks_.end()) {
            book_it->second.removeOrder(order_id);
            if (book_it->second.getOrderCount() == 0) {
                asks_.erase(book_it);
            }
        }
    }
    
    order_locations_.erase(loc_it);
}

void OrderBook::modifyOrder(uint64_t order_id, int side, uint32_t quantity, int32_t price) {
    if (quantity == 0) {
        throw std::invalid_argument("Invalid quantity: 0");
    }
    
    auto loc_it = order_locations_.find(order_id);
    if (loc_it == order_locations_.end()) {
        // Order doesn't exist, add it
        //addOrder(order_id, side, quantity, price);
        throw std::invalid_argument("Modify: Order ID not found");
    }
    
    int old_side = loc_it->second.first;
    int32_t old_price = loc_it->second.second;
    
    // If side or price changed, delete and re-add
    if (old_side != side || old_price != price) {
        deleteOrder(order_id);
        addOrder(order_id, side, quantity, price);
        return;
    }
    
    // Same price and side - just modify quantity
    if (side == SIDE_BUY) {
        auto it = bids_.find(price);
        if (it != bids_.end()) {
            it->second.modifyOrder(order_id, quantity);
        }
    } else {
        auto it = asks_.find(price);
        if (it != asks_.end()) {
            it->second.modifyOrder(order_id, quantity);
        }
    }
}

std::tuple<uint32_t, int32_t, uint32_t, int32_t> OrderBook::getBestBidAsk() const {
    uint32_t bid_qty = 0, ask_qty = 0;
    int32_t bid_price = 0, ask_price = 0;
    
    if (!bids_.empty()) {
        const auto& best_bid = bids_.begin();
        bid_price = best_bid->first;
        bid_qty = best_bid->second.getTotalQuantity();
    }
    
    if (!asks_.empty()) {
        const auto& best_ask = asks_.begin();
        ask_price = best_ask->first;
        ask_qty = best_ask->second.getTotalQuantity();
    }
    
    return std::make_tuple(bid_qty, bid_price, ask_qty, ask_price);
}

void OrderBook::clear() {
    bids_.clear();
    asks_.clear();
    order_locations_.clear();
}

std::size_t OrderBook::getTotalOrders() const {
    std::size_t count = 0;
    for (const auto& [_, level] : bids_) {
        count += level.getOrderCount();
    }
    for (const auto& [_, level] : asks_) {
        count += level.getOrderCount();
    }
    return count;
}

std::size_t OrderBook::getPriceLevels() const {
    return bids_.size() + asks_.size();
}