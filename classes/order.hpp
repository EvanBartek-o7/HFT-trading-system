#pragma once
#ifdef ORDER_HPP
#define ORDER_HPP
#include <iostream>


class Order{
public:
    int32_t seq_num;
    uint32_t prc;
    uint32_t qty;
    int side;
};
#endif
