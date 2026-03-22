#pragma once
#ifndef RISK_SYSTEM_HPP
#define RISK_SYSTEM_HPP

#include <cstdint>
#include "types.hpp"
#include "update_position.hpp"
#include "track_exposure.hpp"
#include "track_PNL.hpp"
#include "../../orderEntry/oe_client.hpp"

// Forward declare to avoid circular include (strategy.hpp includes update_position.hpp)
class Strategy;

class RiskSystem {
public:
    RiskSystem(Strategy& strat, OrderEntryClient& oe, PositionTracker& pos);
    ~RiskSystem();

    // Wire OEClient callbacks to update PositionTracker and PNLTracker on fills
    void wire_callbacks();

    // Called by Strategy before sendNewOrder(); returns true if the order is allowed
    bool check_order(SIDE side, uint32_t qty, int32_t price);

    // Cancel all LIVE / PARTIALLY_FILLED orders
    void cancel_all_orders();

    // Shut down: cancel all orders then signal strategy shutdown
    void shutdown();

    // Accessors for monitoring
    ExposureTracker& get_exposure_tracker() { return exposure_; }
    PNLTracker&      get_pnl_tracker()      { return pnl_; }

private:
    Strategy&         strat_;
    OrderEntryClient& oe_;
    PositionTracker&  pos_;
    ExposureTracker   exposure_;
    PNLTracker        pnl_;
};

#endif // RISK_SYSTEM_HPP
