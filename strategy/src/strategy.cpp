#include "strategy.hpp"

Strategy::Strategy(PositionTracker& pos) : 
    position_(pos)
{}

Strategy::~Strategy() {

}


void Strategy::cancel_all_orders() {

}

void Strategy::shutdown() {
    
}