#pragma once
#ifndef UPDATE_POSITION_HPP
#define UPDATE_POSITION_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"

class PositionTracker {
public:
    PositionTracker();
    ~PositionTracker();

    Quantity update_position(SIDE side, Quantity qty);

    Quantity getPosition()       const { return position_; }
    Quantity getTotalQtyBought() const { return total_qty_bought; }
    Quantity getTotalQtySold()   const { return total_qty_sold; }

private:
    Quantity position_;
    Quantity total_qty_bought;
    Quantity total_qty_sold;
};

#endif // UPDATE_POSITION_HPP