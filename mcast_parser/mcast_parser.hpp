#pragma once
#ifndef MCAST_PARSER_HPP
#define MCAST_PARSER_HPP

#include <string>
#include <cstddef>

#include "dgram.hpp"

class mcast_parser {
public:
    mcast_parser(const std::string& mcast_ip, int flag);

    // Parsed message outputs (use based on msg_type)
    md_header header;
    new_order new_order_msg;
    delete_order delete_order_msg;
    modify_order modify_order_msg;
    trade trade_msg;
    trade_summary trade_summary_msg;
    snapshot_info snapshot_info_msg;

    void parse_dgram(const char* buffer, std::size_t length);
    void clear_dgram();

    MSG_TYPE get_msg_type() const { return header.msg_type; }

private:
    std::string multicast_ip_;
    int is_snapshot_;

    char buffer_[1500];
};

#endif // MCAST_PARSER_HPP