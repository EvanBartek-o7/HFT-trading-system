#include "plo.hpp"
#include <cstddef>

PriceLevel::PriceLevel(int32_t p, uint32_t tq, uint32_t no, uint64_t oid, bool bid)
    : price(p), total_qty(tq), num_orders(no), is_bid(bid)
{
    order_list.push_back(oid);
}

int PriceLevel::ADD(uint64_t oid, uint32_t qty) {
    if (qty == 0) return 1;
    
    total_qty += qty;
    
    std::size_t length = order_list.size();
    order_list.push_back(oid);
    if (length == order_list.size()) return 2;

    num_orders++;
    return 0;
}

int PriceLevel::DEL(uint64_t oid, uint32_t qty) {
    if (total_qty < qty) {
        return 1;
    }
    
    std::size_t length = order_list.size();
    order_list.remove(oid);
    if (length == order_list.size()) return 2;
    
    total_qty -= qty;
    num_orders--;
    return 0;
}

int PriceLevel::MOD(uint64_t oid, int32_t delta_qty) {
    if (static_cast<int32_t>(total_qty) + delta_qty < 0) {
        return 1;
    }
    
    total_qty = static_cast<uint32_t>(static_cast<int32_t>(total_qty) + delta_qty);

    std::size_t length = order_list.size();
    order_list.remove(oid);
    order_list.push_back(oid);
    if (length != order_list.size()) return 2;

    return 0;
}

int PriceLevel::TRD(uint64_t oid, uint32_t qty, bool filled) {
    if (total_qty < qty) return 1;

    total_qty -= qty;
    
    if (filled) {
        std::size_t length = order_list.size();
        order_list.remove(oid);
        if (length == order_list.size()) return 2;
        num_orders--;
    }
    return 0;
}

uint32_t PriceLevel::get_qty() const {
    return total_qty;
}

bool PriceLevel::is_empty() const {
    return num_orders == 0 || total_qty == 0;
}