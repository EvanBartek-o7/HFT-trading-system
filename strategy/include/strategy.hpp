#pragma once
#ifndef STRATEGY_HPP
#define STRATEGY_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"
#include "orderBook.hpp"

class Strategy {
public:
    Quantity update_position();
    Quantity get_total_qty_bought() { return total_qty_bought; }
    Quantity get_total_qty_bought() { return total_qty_sold; }

    void cancel_all_orders();
    void shutdown();

private:
    Quantity total_qty_bought;
    Quantity total_qty_sold;

    Quantity current_position;
};

#endif // STRATEGY_HPP