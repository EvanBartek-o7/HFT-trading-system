#include "orderBook.hpp"
#include <iostream>

OrderBook::OrderBook() {}

OrderBook::~OrderBook() {
    clear();
}

void OrderBook::clear() {
    // Free all PriceLevel objects
    for (auto& pair : priceToPLOMap) {
        delete pair.second;
    }
    priceToPLOMap.clear();
    orderIdToOrderMap.clear();
    
    // Clear heaps (pointers already deleted above)
    while (!maxBidHeap.empty()) maxBidHeap.pop();
    while (!minAskHeap.empty()) minAskHeap.pop();
}

int OrderBook::handleDGram(const DGram& dgram) {
    switch (dgram.header.msg_type) {
        case MSG_TYPE::NEW_ORDER:
            return handleNewOrder(dgram);
        case MSG_TYPE::DELETE_ORDER:
            return handleDeleteOrder(dgram);
        case MSG_TYPE::MODIFY_ORDER:
            return handleModifyOrder(dgram);
        case MSG_TYPE::TRADE:
            return handleTrade(dgram);
        case MSG_TYPE::HEARTBEAT:
        case MSG_TYPE::TRADE_SUMMARY:
        case MSG_TYPE::SNAPSHOT_INFO:
            // Ignore these for now
            return 0;
        default:
            return -1;  // Unknown message type
    }
}

int OrderBook::handleNewOrder(const DGram& dgram) {
    uint64_t order_id = dgram.order_id;
    int32_t price = dgram.price;
    uint32_t quantity = dgram.quantity;
    bool is_bid = (dgram.aggressor_side == SIDE::BUY);

    // Check if order already exists
    if (orderIdToOrderMap.find(order_id) != orderIdToOrderMap.end()) {
        return 1;  // Duplicate order
    }

    // Check if price level exists
    auto it = priceToPLOMap.find(price);
    if (it == priceToPLOMap.end()) {
        // Create new price level
        PriceLevel* newLevel = new PriceLevel(price, quantity, 1, order_id, is_bid);
        priceToPLOMap[price] = newLevel;

        if (is_bid) {
            maxBidHeap.push(newLevel);
        } else {
            minAskHeap.push(newLevel);
        }
    } else {
        // Add to existing price level
        int result = it->second->ADD(order_id, quantity);
        if (result != 0) return result;
    }

    // Track the order
    orderIdToOrderMap[order_id] = {order_id, price, quantity, is_bid};

    return 0;
}

int OrderBook::handleDeleteOrder(const DGram& dgram) {
    uint64_t order_id = dgram.order_id;

    // Find the order
    auto orderIt = orderIdToOrderMap.find(order_id);
    if (orderIt == orderIdToOrderMap.end()) {
        return 1;  // Order not found
    }

    Order& order = orderIt->second;
    int32_t price = order.price;
    uint32_t quantity = order.quantity;

    // Find the price level
    auto ploIt = priceToPLOMap.find(price);
    if (ploIt == priceToPLOMap.end()) {
        return 2;  // Price level not found
    }

    // Delete from price level
    int result = ploIt->second->DEL(order_id, quantity);
    if (result != 0) return result;

    // Remove order from map
    orderIdToOrderMap.erase(orderIt);

    // Clean up empty price level
    if (ploIt->second->is_empty()) {
        removePriceLevel(price);
    }

    return 0;
}

int OrderBook::handleModifyOrder(const DGram& dgram) {
    uint64_t order_id = dgram.order_id;
    uint32_t new_quantity = dgram.quantity;

    // Find the order
    auto orderIt = orderIdToOrderMap.find(order_id);
    if (orderIt == orderIdToOrderMap.end()) {
        return 1;  // Order not found
    }

    Order& order = orderIt->second;
    int32_t price = order.price;
    int32_t delta_qty = static_cast<int32_t>(new_quantity) - static_cast<int32_t>(order.quantity);

    // Find the price level
    auto ploIt = priceToPLOMap.find(price);
    if (ploIt == priceToPLOMap.end()) {
        return 2;  // Price level not found
    }

    // Modify on price level
    int result = ploIt->second->MOD(order_id, delta_qty);
    if (result != 0) return result;

    // Update order quantity
    order.quantity = new_quantity;

    return 0;
}

int OrderBook::handleTrade(const DGram& dgram) {
    uint64_t order_id = dgram.order_id;
    uint32_t trade_qty = dgram.quantity;

    // Find the order
    auto orderIt = orderIdToOrderMap.find(order_id);
    if (orderIt == orderIdToOrderMap.end()) {
        return 1;  // Order not found
    }

    Order& order = orderIt->second;
    int32_t price = order.price;

    // Find the price level
    auto ploIt = priceToPLOMap.find(price);
    if (ploIt == priceToPLOMap.end()) {
        return 2;  // Price level not found
    }

    // Determine if fully filled
    bool filled = (trade_qty >= order.quantity);

    // Execute trade on price level
    int result = ploIt->second->TRD(order_id, trade_qty, filled);
    if (result != 0) return result;

    if (filled) {
        // Remove order
        orderIdToOrderMap.erase(orderIt);

        // Clean up empty price level
        if (ploIt->second->is_empty()) {
            removePriceLevel(price);
        }
    } else {
        // Update remaining quantity
        order.quantity -= trade_qty;
    }

    return 0;
}

void OrderBook::removePriceLevel(int32_t price) {
    auto it = priceToPLOMap.find(price);
    if (it != priceToPLOMap.end()) {
        delete it->second;
        priceToPLOMap.erase(it);
    }
    // Note: stale pointers in heaps will be cleaned by cleanBidHeap/cleanAskHeap
}

void OrderBook::cleanBidHeap() {
    while (!maxBidHeap.empty()) {
        PriceLevel* top = maxBidHeap.top();
        // Check if this price level still exists and is not empty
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
        // Check if this price level still exists and is not empty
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
        return -1;  // No valid spread
    }
    
    return bestAsk->price - bestBid->price;
}

void OrderBook::printBook() const {
    std::cout << "\n=== ORDER BOOK ===" << std::endl;
    
    // Collect asks (need to iterate through map since we can't iterate heap)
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
    
    // Sort asks ascending (lowest first, displayed at bottom near spread)
    std::sort(asks.begin(), asks.end(), [](PriceLevel* a, PriceLevel* b) {
        return a->price > b->price;  // Highest ask at top
    });
    
    // Sort bids descending (highest first, displayed at top near spread)
    std::sort(bids.begin(), bids.end(), [](PriceLevel* a, PriceLevel* b) {
        return a->price > b->price;  // Highest bid at top
    });
    
    // Print asks (highest to lowest)
    std::cout << "      ASKS" << std::endl;
    std::cout << "  Price    | Qty    | Orders" << std::endl;
    std::cout << "  ---------+--------+-------" << std::endl;
    for (const auto& plo : asks) {
        std::printf("  %8d | %6u | %u\n", plo->price, plo->total_qty, plo->num_orders);
    }
    
    // Print spread
    std::cout << "  ========= SPREAD =========" << std::endl;
    
    // Print bids (highest to lowest)
    for (const auto& plo : bids) {
        std::printf("  %8d | %6u | %u\n", plo->price, plo->total_qty, plo->num_orders);
    }
    std::cout << "  ---------+--------+-------" << std::endl;
    std::cout << "      BIDS" << std::endl;
    
    std::cout << "\nTotal Orders: " << orderIdToOrderMap.size();
    std::cout << " | Price Levels: " << priceToPLOMap.size() << std::endl;
    std::cout << "===================\n" << std::endl;
}