#include "update_position.hpp"

PositionTracker::PositionTracker() : 
    position_(0), 
    total_qty_bought(0), 
    total_qty_sold(0) 
{}


PositionTracker::~PositionTracker() {

}
    
Quantity PositionTracker::update_position(SIDE side, Quantity qty) {
    if (side == SIDE::BUY) {
        total_qty_bought += qty;
        position_ += qty;
    } else if (side == SIDE::SELL) {
        total_qty_sold += qty;
        position_ -= qty;
    }
    return position_;
}