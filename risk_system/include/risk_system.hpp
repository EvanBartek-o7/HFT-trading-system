#pragma once
#ifndef RISK_SYSTEM_HPP
#define RISK_SYSTEM_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"
#include "orderBook.hpp"
#include "strategy.hpp"
#include "track_exposure.hpp"
#include "track_PNL.hpp"
#include "update_position.hpp"

class RiskSystem {
public:
    RiskSystem();
    ~RiskSystem();

    // Quantity update_position();
    // Quantity track_exposure();
    // int track_PNL();
    
    void risk_assessment();
    void cancel_all_orders();

    void shutdown();

private:
    Quantity current_position;
    int calculated_PNL;
};

#endif // RISK_SYSTEM_HPP