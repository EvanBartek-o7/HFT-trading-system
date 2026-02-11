#pragma once
#ifndef MCAST_PARSER_HPP
#define MCAST_PARSER_HPP

#include <string>
#include <cstddef>
#include <vector>
#include <variant>

#include "../classes/dgram.hpp"

// Variant to hold any message type
using ParsedMessage = std::variant<std::monostate, new_order, delete_order, modify_order, trade, trade_summary, snapshot_info>;

struct ParsedPacket {
    MSG_TYPE msg_type;
    ParsedMessage message;
    uint32_t seq_num;
};

class mcast_parser {
public:
    mcast_parser(const std::string& mcast_ip, int flag);

    // Parse entire packet, returns vector of parsed messages
    std::vector<ParsedPacket> parse_packet(const char* buffer, std::size_t length);

    // Parse entire snapshot packet, returns vector of parsed messages
    std::vector<snapshot_info> parse_snapshot_packet(const char* buffer, std::size_t length);
    

private:
    // Parse single message at offset, returns bytes consumed (0 on error)
    std::size_t parse_single_message(const char* buffer, std::size_t remaining, ParsedPacket& out);

    // Parse snapshot message at offset, returns bytes consumed (0 on error)
    std::size_t parse_snapshot_info(const char* buffer, std::size_t remaining, snapshot_info& out);
};

#endif // MCAST_PARSER_HPP