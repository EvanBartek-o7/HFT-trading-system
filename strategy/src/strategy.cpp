#include "strategy.hpp"

Strategy::Strategy(PositionTracker& pos, OrderEntryClient& oe)
    : position_(pos)
    , oe_(oe)
{}

Strategy::~Strategy() {}

void Strategy::cancel_all_orders() {
    for (const auto& [id, order] : oe_.orders()) {
        if (order.state == OrderState::LIVE ||
            order.state == OrderState::PARTIALLY_FILLED) {
            oe_.sendDeleteOrder(id);
        }
    }
}

void Strategy::shutdown() {
    cancel_all_orders();
}
