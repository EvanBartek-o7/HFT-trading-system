#ifndef PRICELEVEL_HPP
#define PRICELEVEL_HPP

#include <unordered_map>
#include <cstdint>
#include <cstddef>  // for size_t
#include "types.hpp"

class PriceLevel {
public:
    explicit PriceLevel(Price price);
    
    void addOrder(OrderId order_id, Quantity quantity);
    void removeOrder(OrderId order_id);
    void modifyOrder(OrderId order_id, Quantity new_quantity);
    
    Price getPrice() const { return price_; }
    Quantity getTotalQuantity() const { return total_quantity_; }
    std::size_t getOrderCount() const { return order_count_; }
    const std::unordered_map<OrderId, Quantity>& getOrders() const { return orders_; }

private:
    Price price_;
    Quantity total_quantity_;
    std::size_t order_count_;
    std::unordered_map<OrderId, Quantity> orders_;
};

#endif // PRICELEVEL_HPP