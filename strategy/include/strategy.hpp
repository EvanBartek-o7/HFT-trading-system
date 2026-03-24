#pragma once
#ifndef STRATEGY_HPP
#define STRATEGY_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"
#include "orderBook.hpp"
#include "update_position.hpp"
#include "../../orderEntry/oe_client.hpp"

class Strategy {
public:
    Strategy(PositionTracker& pos, OrderEntryClient& oe);
    ~Strategy();

    Quantity get_total_qty_bought() { return position_.getTotalQtyBought(); }
    Quantity get_total_qty_sold()   { return position_.getTotalQtySold(); }
    Quantity get_position()         { return position_.getPosition(); }

    void cancel_all_orders();
    void shutdown();

private:
    PositionTracker&  position_;
    OrderEntryClient& oe_;
};

#endif // STRATEGY_HPP
