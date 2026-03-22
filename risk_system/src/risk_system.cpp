#include "risk_system.hpp"
#include "strategy.hpp"

RiskSystem::RiskSystem(Strategy& strat, OrderEntryClient& oe, PositionTracker& pos)
    : strat_(strat)
    , oe_(oe)
    , pos_(pos)
    , exposure_(oe, pos)
    , pnl_(pos)
{}

RiskSystem::~RiskSystem() {}

void RiskSystem::wire_callbacks() {
    oe_.callbacks.on_fill = [this](const order_fill& f) {
        const TrackedOrder* order = oe_.getOrder(f.order_id);
        if (order) {
            pos_.update_position(order->side, Quantity{f.quantity});
            pnl_.on_fill(order->side, f.quantity, f.price);
        }
    };
}

bool RiskSystem::check_order(SIDE side, uint32_t qty, int32_t price) {
    // Placeholder — exposure and limit checks will be added in homework item 4
    (void)side; (void)qty; (void)price;
    return true;
}

void RiskSystem::cancel_all_orders() {
    for (const auto& [id, order] : oe_.orders()) {
        if (order.state == OrderState::LIVE ||
            order.state == OrderState::PARTIALLY_FILLED) {
            oe_.sendDeleteOrder(id);
        }
    }
}

void RiskSystem::shutdown() {
    cancel_all_orders();
    strat_.shutdown();
}
