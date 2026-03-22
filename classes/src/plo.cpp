#include "plo.hpp"
#include <stdexcept>

PriceLevel::PriceLevel(Price price) 
    : price(price), total_quantity(0), order_count(0) {}

void PriceLevel::addOrder(OrderId order_id, Quantity order_quantity) {
    total_quantity += order_quantity;
    order_count++;
    orders.push_back(order_id);
}

void PriceLevel::removeOrder(OrderId order_id, Quantity order_quantity) {
    if (order_count == 0) {
        throw std::runtime_error("Remove: No orders to remove");
    }

    total_quantity -= order_quantity;
    order_count--;
    orders.remove(order_id);  
}

void PriceLevel::modifyQuantity(Quantity quantity_change) {
    if (order_count == 0) {
        throw std::runtime_error("Modify: No orders to modify");
    }
    total_quantity -= quantity_change;
}