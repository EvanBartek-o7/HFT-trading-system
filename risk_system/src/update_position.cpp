#include "update_position.hpp"

PositionTracker::PositionTracker() : 
    position_(0), 
    total_qty_bought(0), 
    total_qty_sold(0) 
{}


PositionTracker::~PositionTracker() {

}
    
Quantity PositionTracker::UpdatePosition(Side side, Quantity qty_bought, Quantity qty_sold) {
    if (side == BUY) {
        total_qty_bought += qty_bought;
        position_ += qty_bought;
    }
    else if (side == SELL) {
        total_qty_sold += qty_sold;
        position_ -= qty_sold;
    }
    return position_;
}