#include "strategy.hpp"

Strategy::Strategy(PositionTracker& pos, OrderEntryClient& oe)
    : position_(pos)
    , oe_(oe)
{}

Strategy::~Strategy() {}

void Strategy::cancel_all_orders() {
    oe_.cancel_all_orders();
}

void Strategy::shutdown() {
    cancel_all_orders();
}
