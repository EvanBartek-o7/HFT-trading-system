#include "orderBook.hpp"
#include <iostream>
#include <algorithm>

OrderBook::OrderBook() {}

OrderBook::~OrderBook() {
    clear();
}

void OrderBook::clear() {
    for (auto& pair : priceToPLOMap) {
        delete pair.second;
    }
    priceToPLOMap.clear();
    orderIdToOrderMap.clear();
    
    while (!maxBidHeap.empty()) maxBidHeap.pop();
    while (!minAskHeap.empty()) minAskHeap.pop();
}

int OrderBook::handleNewOrder(const new_order& msg) {
    // Convert from wire format to strong types
    OrderId order_id(msg.order_id);
    Symbol symbol(msg.symbol);
    Price price(msg.price);
    Quantity quantity(msg.quantity);
    SIDE side = msg.side;

    // Validate side
    if (side != SIDE::BUY && side != SIDE::SELL) {
        std::cerr << "ERROR: Invalid side value " << static_cast<int>(side) 
                  << " for NEW_ORDER (order_id=" << order_id.raw() << ")" << std::endl;
        return OB_ERR_INVALID_SIDE;
    }

    bool is_bid = (side == SIDE::BUY);

    // Check if order already exists (active OR deleted)
    auto existingIt = orderIdToOrderMap.find(order_id);
    if (existingIt != orderIdToOrderMap.end()) {
        std::cerr << "ERROR: Duplicate order_id " << order_id.raw() << std::endl;
        return OB_ERR_DUPLICATE_ORDER;
    }

    // Check if price level exists
    auto it = priceToPLOMap.find(price);
    if (it == priceToPLOMap.end()) {
        PriceLevel* newLevel = new PriceLevel(price, quantity, 1, order_id, is_bid);
        priceToPLOMap[price] = newLevel;

        if (is_bid) {
            maxBidHeap.push(newLevel);
        } else {
            minAskHeap.push(newLevel);
        }
    } else {
        int result = it->second->ADD(order_id, quantity);
        if (result != 0) return result;
    }

    orderIdToOrderMap[order_id] = Order{order_id, symbol, price, quantity, is_bid, false};

    return OB_SUCCESS;
}

int OrderBook::handleDeleteOrder(const delete_order& msg) {
    OrderId order_id(msg.order_id);

    auto orderIt = orderIdToOrderMap.find(order_id);
    if (orderIt == orderIdToOrderMap.end()) {
        std::cerr << "ERROR: DELETE_ORDER for unknown order_id " << order_id.raw() << std::endl;
        return OB_ERR_ORDER_NOT_FOUND;
    }

    Order& order = orderIt->second;
    
    if (order.is_deleted) {
        return OB_ERR_ORDER_NOT_FOUND;
    }

    Price price = order.price;
    Quantity quantity = order.quantity;

    auto ploIt = priceToPLOMap.find(price);
    if (ploIt == priceToPLOMap.end()) {
        std::cerr << "ERROR: Price level not found for price " << price.raw() << std::endl;
        return OB_ERR_PRICE_LEVEL_NOT_FOUND;
    }

    int result = ploIt->second->DEL(order_id, quantity);
    if (result != 0) return result;

    order.is_deleted = true;

    if (ploIt->second->is_empty()) {
        removePriceLevel(price);
    }

    return OB_SUCCESS;
}

int OrderBook::handleModifyOrder(const modify_order& msg) {
    OrderId order_id(msg.order_id);
    Quantity new_quantity(msg.quantity);
    Price new_price(msg.price);

    auto orderIt = orderIdToOrderMap.find(order_id);
    if (orderIt == orderIdToOrderMap.end()) {
        std::cerr << "ERROR: MODIFY_ORDER for unknown order_id " << order_id.raw() << std::endl;
        return OB_ERR_ORDER_NOT_FOUND;
    }

    Order& order = orderIt->second;
    
    if (order.is_deleted) {
        return OB_ERR_ORDER_NOT_FOUND;
    }

    Price price = order.price;
    int32_t delta_qty = static_cast<int32_t>(new_quantity.raw()) - static_cast<int32_t>(order.quantity.raw());

    auto ploIt = priceToPLOMap.find(price);
    if (ploIt == priceToPLOMap.end()) {
        std::cerr << "ERROR: Price level not found for price " << price.raw() << std::endl;
        return OB_ERR_PRICE_LEVEL_NOT_FOUND;
    }
    

    if (price != new_price){
        // Remove from old price level
        int result = ploIt->second->DEL(order_id, order.quantity);
        if (result != 0) return result;

        if (ploIt->second->is_empty()) {
            removePriceLevel(price);
        }

        // Add to new price level
        auto newPloIt = priceToPLOMap.find(new_price);
        if (newPloIt == priceToPLOMap.end()) {
            PriceLevel* newLevel = new PriceLevel(new_price, new_quantity, 1, order_id, order.is_bid);
            priceToPLOMap[new_price] = newLevel;

            if (order.is_bid) {
                maxBidHeap.push(newLevel);
            } else {
                minAskHeap.push(newLevel);
            }
        } else {
            int result = newPloIt->second->ADD(order_id, new_quantity);
            if (result != 0) return result;
        }

        order.price = new_price;
    }
    else{
        int result = ploIt->second->MOD(order_id, delta_qty);
        if (result != 0) return result;
    }
    order.quantity = new_quantity;

    return OB_SUCCESS;
}

int OrderBook::handleTrade(const trade& msg) {
    OrderId order_id(msg.order_id);
    Quantity trade_qty(msg.quantity);

    auto orderIt = orderIdToOrderMap.find(order_id);
    if (orderIt == orderIdToOrderMap.end()) {
        std::cerr << "ERROR: TRADE for unknown order_id " << order_id.raw() << std::endl;
        return OB_ERR_ORDER_NOT_FOUND;
    }

    Order& order = orderIt->second;
    
    if (order.is_deleted) {
        return OB_ERR_ORDER_NOT_FOUND;
    }

    Price price = order.price;

    auto ploIt = priceToPLOMap.find(price);
    if (ploIt == priceToPLOMap.end()) {
        std::cerr << "ERROR: Price level not found for price " << price.raw() << std::endl;
        return OB_ERR_PRICE_LEVEL_NOT_FOUND;
    }

    bool filled = (trade_qty >= order.quantity);

    int result = ploIt->second->TRD(order_id, trade_qty, filled);
    if (result != 0) return result;

    if (filled) {
        order.is_deleted = true;

        if (ploIt->second->is_empty()) {
            removePriceLevel(price);
        }
    } else {
        order.quantity -= trade_qty;
    }

    return OB_SUCCESS;
}

void OrderBook::removePriceLevel(Price price) {
    auto it = priceToPLOMap.find(price);
    if (it != priceToPLOMap.end()) {
        delete it->second;
        priceToPLOMap.erase(it);
    }
}

void OrderBook::cleanBidHeap() {
    while (!maxBidHeap.empty()) {
        PriceLevel* top = maxBidHeap.top();
        auto it = priceToPLOMap.find(top->price);
        if (it == priceToPLOMap.end() || it->second != top || top->is_empty()) {
            maxBidHeap.pop();
        } else {
            break;
        }
    }
}

void OrderBook::cleanAskHeap() {
    while (!minAskHeap.empty()) {
        PriceLevel* top = minAskHeap.top();
        auto it = priceToPLOMap.find(top->price);
        if (it == priceToPLOMap.end() || it->second != top || top->is_empty()) {
            minAskHeap.pop();
        } else {
            break;
        }
    }
}

PriceLevel* OrderBook::getBestBid() {
    cleanBidHeap();
    if (maxBidHeap.empty()) return nullptr;
    return maxBidHeap.top();
}

PriceLevel* OrderBook::getBestAsk() {
    cleanAskHeap();
    if (minAskHeap.empty()) return nullptr;
    return minAskHeap.top();
}

int32_t OrderBook::getSpread() {
    PriceLevel* bestBid = getBestBid();
    PriceLevel* bestAsk = getBestAsk();
    
    if (!bestBid || !bestAsk) {
        return -1;
    }
    
    return (bestAsk->price - bestBid->price).raw();
}

void OrderBook::printBook() const {
    std::cout << "\n=== ORDER BOOK ===" << std::endl;
    
    std::vector<PriceLevel*> asks;
    std::vector<PriceLevel*> bids;
    
    for (const auto& pair : priceToPLOMap) {
        PriceLevel* plo = pair.second;
        if (plo->is_bid) {
            bids.push_back(plo);
        } else {
            asks.push_back(plo);
        }
    }
    
    std::sort(asks.begin(), asks.end(), [](PriceLevel* a, PriceLevel* b) {
        return a->price > b->price;
    });
    
    std::sort(bids.begin(), bids.end(), [](PriceLevel* a, PriceLevel* b) {
        return a->price > b->price;
    });
    
    std::cout << "      ASKS" << std::endl;
    std::cout << "  Price    | Qty    | Orders" << std::endl;
    std::cout << "  ---------+--------+-------" << std::endl;
    for (const auto& plo : asks) {
        std::printf("  %8d | %6u | %u\n", plo->price.raw(), plo->total_qty.raw(), plo->num_orders);
    }
    
    std::cout << "  ========= SPREAD =========" << std::endl;
    
    for (const auto& plo : bids) {
        std::printf("  %8d | %6u | %u\n", plo->price.raw(), plo->total_qty.raw(), plo->num_orders);
    }
    std::cout << "  ---------+--------+-------" << std::endl;
    std::cout << "      BIDS" << std::endl;
    
    std::cout << "\nTotal Orders: " << orderIdToOrderMap.size();
    std::cout << " | Price Levels: " << priceToPLOMap.size() << std::endl;
    std::cout << "===================\n" << std::endl;
}