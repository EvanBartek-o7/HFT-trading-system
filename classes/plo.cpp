#include "plo.hpp"
#include <cstddef>

PriceLevel::PriceLevel(Price p, Quantity tq, uint32_t no, OrderId oid, bool bid)
    : price(p), total_qty(tq), num_orders(no), is_bid(bid)
{
    order_list.push_back(oid);
}

int PriceLevel::ADD(OrderId oid, Quantity qty) {
    if (qty.raw() == 0) return 1;
    
    total_qty += qty;
    
    std::size_t length = order_list.size();
    order_list.push_back(oid);
    if (length == order_list.size()) return 2;

    num_orders++;
    return 0;
}

int PriceLevel::DEL(OrderId oid, Quantity qty) {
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

int PriceLevel::MOD(OrderId oid, int32_t delta_qty) {
    if (static_cast<int32_t>(total_qty.raw()) + delta_qty < 0) {
        return 1;
    }
    
    total_qty = Quantity(static_cast<uint32_t>(static_cast<int32_t>(total_qty.raw()) + delta_qty));

    std::size_t length = order_list.size();
    order_list.remove(oid);
    order_list.push_back(oid);
    if (length != order_list.size()) return 2;

    return 0;
}

int PriceLevel::TRD(OrderId oid, Quantity qty, bool filled) {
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

Quantity PriceLevel::get_qty() const {
    return total_qty;
}

bool PriceLevel::is_empty() const {
    return num_orders == 0 || total_qty.raw() == 0;
}