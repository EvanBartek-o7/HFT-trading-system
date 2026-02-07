#pragma once
#ifndef MCAST_PARSER_HPP
#define MCAST_PARSER_HPP

#include <string>
#include <cstddef>

#include "../classes/dgram.hpp"

class mcast_parser {
public:
    mcast_parser(const std::string& mcast_ip, int flag);

    DGram output_dgram;

    void parse_dgram(const char* buffer, size_t length);
    void clear_dgram();

private:
    std::string multicast_ip_;
    int is_snapshot_;

    // Raw receive buffer
    char buffer_[1500];

    DGram dgram;
};

#endif // MCAST_PARSER_HPP
