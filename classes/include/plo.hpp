#ifndef PRICELEVEL_HPP
#define PRICELEVEL_HPP

#include <unordered_map>
#include <cstdint>
#include <cstddef>  // for size_t
#include <list>
#include "types.hpp"

class PriceLevel {
public:
    explicit PriceLevel(Price price);
    Price price;
    Quantity total_quantity;
    std::size_t order_count;
    std::list<OrderId> orders;
    void addOrder(OrderId order_id, Quantity quantity);
    void removeOrder(OrderId order_id, Quantity quantity);
    void modifyQuantity(Quantity quantity_change);
};

#endif // PRICELEVEL_HPP