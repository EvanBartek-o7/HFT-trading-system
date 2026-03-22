#pragma once
#ifndef STRATEGY_HPP
#define STRATEGY_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"
#include "orderBook.hpp"
#include "update_position.hpp"

class Strategy {
public:
    Strategy(PositionTracker& pos);
    ~Strategy();

    Quantity get_total_qty_bought() { return total_qty_bought; }
    Quantity get_total_qty_sold() { return total_qty_sold; }
    Quantity get_position() { return position_; }

    void cancel_all_orders();
    void shutdown();

private:
    PositionTracker& position_;
};

#endif // STRATEGY_HPP