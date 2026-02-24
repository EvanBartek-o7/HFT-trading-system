#include "plo.hpp"
#include <stdexcept>

PriceLevel::PriceLevel(Price price) 
    : price_(price), total_quantity_(0), order_count_(0) {}

void PriceLevel::addOrder(OrderId order_id, Quantity quantity) {
    if (quantity.raw() == 0) {
        throw std::invalid_argument("Invalid quantity: 0");
    }
    // Check if order already exists
    if (orders_.find(order_id) != orders_.end()) {
        throw std::invalid_argument("New: Order already exists");
    }
    orders_[order_id] = quantity;
    total_quantity_ += quantity;
    order_count_++;
}

void PriceLevel::removeOrder(OrderId order_id) {
    auto it = orders_.find(order_id);
    if (it != orders_.end()) {
        total_quantity_ -= it->second;
        orders_.erase(it);
        order_count_--;
    }
    else {
        // Order doesn't exist, ignore
        throw std::invalid_argument("Remove: Order ID not found");
    }
}

void PriceLevel::modifyOrder(OrderId order_id, Quantity new_quantity) {
    if (new_quantity.raw() == 0) {
        throw std::invalid_argument("Invalid quantity: 0");
    }
    auto it = orders_.find(order_id);
    if (it != orders_.end()) {
        total_quantity_ = total_quantity_ - it->second + new_quantity;
        it->second = new_quantity;
    } else {
        throw std::invalid_argument("Modify: Order ID not found");
    }
}