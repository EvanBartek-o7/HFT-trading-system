#pragma once
#ifndef PRICELEVEL_HPP
#define PRICELEVEL_HPP

#include <list>
#include <cstdint>
#include "types.hpp"

class PriceLevel {
public:
    Price price;
    Quantity total_qty;
    uint32_t num_orders;
    bool is_bid;

    // FIFO order priority
    std::list<OrderId> order_list;

    PriceLevel(Price p, Quantity tq, uint32_t no, OrderId oid, bool bid);

    int ADD(OrderId oid, Quantity qty);
    int DEL(OrderId oid, Quantity qty);
    int MOD(OrderId oid, int32_t delta_qty);
    int TRD(OrderId oid, Quantity qty, bool filled);

    Quantity get_qty() const;
    bool is_empty() const;
};

#endif // PRICELEVEL_HPP