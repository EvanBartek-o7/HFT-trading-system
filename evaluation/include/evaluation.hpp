#pragma once
#ifndef EVALUATION_HPP
#define EVALUATION_HPP

#include <cstdint>
#include <string>
#include <algorithm>
#include "types.hpp"
#include "orderBook.hpp"
#include "update_position.hpp"
#include "../../orderEntry/include/oe_client.hpp"

class Evaluation {
public:
    // Signals
    // Buy/Not buy @ price
    // If shift in market based on signal, go to strategy to make order
    Evaluation();
    ~Evaluation();


    // Read trade date
    // Check order books to see if price changes BBO
    // Send output to strat saying buy at X price/Cancel at X price
    
private:

};

#endif // STRATEGY_HPP
