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

private:

};

#endif // STRATEGY_HPP
