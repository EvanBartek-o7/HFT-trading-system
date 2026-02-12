#include "plo.hpp"
#include <cstddef>
//#include <algorithm> // Required for std::find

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
        return 1; //invalid delete quantity
    }
    if (this->is_empty()) return 6; //price level is empty, cannot delete
    if (order_list.empty()) return 5; //no orders to delete
    
    std::size_t length = order_list.size();
    order_list.remove(oid);
    if (length == order_list.size()) return 2; //order_id not found in this price level
    
    total_qty -= qty;
    num_orders--;
    return 0;
}

int PriceLevel::MOD(OrderId oid, int32_t delta_qty) {
    if (static_cast<int32_t>(total_qty.raw()) + delta_qty < 0) {
        return 1; //invalid modify quantity 
    }
    if (this->is_empty()) return 6; //price level is empty, cannot modify
    if (order_list.empty()) return 5; //no orders to modify
    
    total_qty = Quantity(static_cast<uint32_t>(static_cast<int32_t>(total_qty.raw()) + delta_qty));

    std::size_t length = order_list.size();
    order_list.remove(oid);
    if (length == order_list.size()) return 2; //order_id not found in this price level
    order_list.push_back(oid);
    if (length != order_list.size()) return 3; //order_id not added back to the end of the list

    

    return 0;
}

int PriceLevel::TRD(OrderId oid, Quantity qty, bool filled) {
    // Validate trade conditions
    if (this->is_empty()) return 6; //price level is empty, cannot trade
    if (total_qty < qty) return 1; //invalid trade quantity
    if (order_list.empty()) return 5; //no orders to trade against
    if (order_list.front() != oid) return 3; //not the oldest order, should not be traded against
    //if (std::find(order_list.begin(), order_list.end(), oid) == order_list.end()) return 4; //order_id not found in this price level

    //if not filled, decerement qty and return
    total_qty -= qty;
    
    if (filled) {
        std::size_t length = order_list.size();
        order_list.remove(oid);
        if (length == order_list.size()) return 2; //order_id not removed from this price level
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