#pragma once
#ifndef PRICELEVEL_HPP
#define PRICELEVEL_HPP

#include <list>
#include <cstdint>

class PriceLevel {
public:
    int32_t price;
    uint32_t total_qty;
    uint32_t num_orders;
    bool is_bid;

    // FIFO order priority
    std::list<uint64_t> order_list;

    PriceLevel(int32_t p, uint32_t tq, uint32_t no, uint64_t oid, bool bid);

    int ADD(uint64_t oid, uint32_t qty);
    int DEL(uint64_t oid, uint32_t qty);
    int MOD(uint64_t oid, int32_t delta_qty);
    int TRD(uint64_t oid, uint32_t qty, bool filled);

    uint32_t get_qty() const;
    bool is_empty() const;
};

#endif // PRICELEVEL_HPP