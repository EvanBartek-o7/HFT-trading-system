#ifndef PRICELEVEL_HPP
#define PRICELEVEL_HPP

#include <unordered_map>
#include <cstdint>
#include <cstddef>  // for size_t
#include "types.hpp"

class PriceLevel {
public:
    explicit PriceLevel(int32_t price);
    
    void addOrder(uint64_t order_id, uint32_t quantity);
    void removeOrder(uint64_t order_id);
    void modifyOrder(uint64_t order_id, uint32_t new_quantity);
    
    int32_t getPrice() const { return price_; }
    uint32_t getTotalQuantity() const { return total_quantity_; }
    std::size_t getOrderCount() const { return order_count_; }
    const std::unordered_map<uint64_t, uint32_t>& getOrders() const { return orders_; }

private:
    int32_t price_;
    uint32_t total_quantity_;
    std::size_t order_count_;
    std::unordered_map<uint64_t, uint32_t> orders_;
};

#endif // PRICELEVEL_HPP