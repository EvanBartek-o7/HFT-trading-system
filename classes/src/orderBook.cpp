#include "orderBook.hpp"
#include <algorithm>
#include <stdexcept>

OrderBook::OrderBook(Symbol symbol) : symbol_(symbol) {}

void OrderBook::addOrder(OrderId order_id, SIDE side, Quantity quantity, Price price) {
    //check for valid quantity
    if (quantity.raw() == 0) {
        throw std::invalid_argument("Add:Invalid quantity: 0");
    }
    
    // Check if order already exists 
    if (order_table_.find(order_id) != order_table_.end()) {
        // std::cout << "Order ID: " << order_id << std::endl;
        throw std::invalid_argument("Add: Order ID already exists");
        return;
    }
    
    //add order to order table
    order_table_[order_id] = OrderInfo{side, price, quantity};
    
    //add to correct heap side
    if (side == SIDE::BUY) {
        auto price_it = bids_.find(price);
        //if price level doesn't exist, create it
        if (price_it == bids_.end()) {
            price_it = bids_.emplace(price, PriceLevel(price)).first;
        }
        price_it->second.addOrder(order_id, quantity);
    } else {
        auto price_it = asks_.find(price);
        //if price level doesn't exist, create it
        if (price_it == asks_.end()) {
            price_it = asks_.emplace(price, PriceLevel(price)).first;
        }
        price_it->second.addOrder(order_id, quantity);
    }
}

bool OrderBook::hasOrder(OrderId order_id) const {
    return order_table_.find(order_id) != order_table_.end();
}

void OrderBook::deleteOrder(OrderId order_id) {
    auto order_it = order_table_.find(order_id);
    if (order_it == order_table_.end()) {
        throw std::invalid_argument("Delete: Order ID not found");
        // Move onto next book
    }
    
    //get order info
    OrderInfo& order_info = order_it->second;
    
    //check side
    if (order_info.side == SIDE::BUY) {
        //find plo
        auto plo_it = bids_.find(order_info.price);
        if (plo_it != bids_.end()) {
            //remove order from plo
            plo_it->second.removeOrder(order_id, order_info.qty);
            if (plo_it->second.order_count == 0) {
                //remove plo if empty
                bids_.erase(plo_it);
            }
        }
    } else { //repeat for ask side
        auto plo_it = asks_.find(order_info.price);
        if (plo_it != asks_.end()) {
            plo_it->second.removeOrder(order_id, order_info.qty);
            if (plo_it->second.order_count == 0) {
                asks_.erase(plo_it);
            }
        }
    }
    
    //remove from order table
    order_table_.erase(order_it);
}

void OrderBook::modifyOrder(OrderId order_id, SIDE side, Quantity quantity, Price price) {
    //let delete and add handle checks

    //delete old order
    deleteOrder(order_id);
    //add new order with same ID but updated info
    addOrder(order_id, side, quantity, price);

}

std::tuple<Quantity, Price, Quantity, Price> OrderBook::getBestBidAsk() const {
    Quantity bid_qty{0}, ask_qty{0};
    Price bid_price{0}, ask_price{0};
    
    if (!bids_.empty()) {
        const auto& best_bid = bids_.begin();
        bid_price = best_bid->first;
        bid_qty = best_bid->second.total_quantity;
    }
    
    if (!asks_.empty()) {
        const auto& best_ask = asks_.begin();
        ask_price = best_ask->first;
        ask_qty = best_ask->second.total_quantity;
    }
    
    return std::make_tuple(bid_qty, bid_price, ask_qty, ask_price);
}

OrderInfo& OrderBook::getOrderInfo(OrderId order_id){
    auto order_it = order_table_.find(order_id);
    if (order_it == order_table_.end()) {
        throw std::invalid_argument("GetOrderInfo: Order ID not found");
    }
    return order_it->second;
}

void OrderBook::tradeOrder(OrderId order_id, Quantity trade_qty) {
    auto& order_info = getOrderInfo(order_id);
    
    //check if trade quantity is valid
    if (trade_qty > order_info.qty) {
        throw std::invalid_argument("Trade: Trade quantity exceeds order quantity");
    }
    
    // Update the order quantity
    Quantity remaining = Quantity(order_info.qty.raw() - trade_qty.raw());
    
    // If the order is fully filled, remove it
    if (remaining.raw() == 0) {
        deleteOrder(order_id);
    } else {
        order_info.qty = remaining;
        SIDE side = order_info.side;
        Price price = order_info.price;

        if (side == SIDE::BUY) {
            auto& side_map = bids_;

            auto plo_it = side_map.find(price);
            if (plo_it != side_map.end()) {
                plo_it->second.modifyQuantity(trade_qty);
            }

        } else {
            auto& side_map = asks_;

            auto plo_it = side_map.find(price);
            if (plo_it != side_map.end()) {
                plo_it->second.modifyQuantity(trade_qty);
            }
        }

        // Position tracking
        
    }

}

void OrderBook::clear() {
    bids_.clear();
    asks_.clear();
    order_table_.clear();
}

std::size_t OrderBook::getTotalOrders() const {
    std::size_t count = 0;
    for (const auto& [_, level] : bids_) {
        count += level.order_count;
    }
    for (const auto& [_, level] : asks_) {
        count += level.order_count;
    }
    return count;
}

std::size_t OrderBook::getPriceLevels() const {
    return bids_.size() + asks_.size();
}