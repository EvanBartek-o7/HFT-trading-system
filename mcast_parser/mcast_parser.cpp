#include "mcast_parser.hpp"
#include <cstring>
#include <iostream>

mcast_parser::mcast_parser(const std::string& mcast_ip, int flag)
    : multicast_ip_(mcast_ip),
      is_snapshot_(flag)
{
}

std::vector<ParsedPacket> mcast_parser::parse_packet(const char* buffer, std::size_t length) {
    std::vector<ParsedPacket> messages;

    if (!buffer || length < sizeof(md_header)) {
        return messages;
    }

    std::size_t offset = 0;

    while (offset < length) {
        std::size_t remaining = length - offset;

        // Need at least a header
        if (remaining < sizeof(md_header)) {
            break;
        }

        ParsedPacket packet;
        std::size_t consumed = parse_single_message(buffer + offset, remaining, packet);

        if (consumed == 0) {
            // Parse error, skip rest of packet
            break;
        }

        messages.push_back(packet);
        offset += consumed;
    }

    return messages;
}

std::size_t mcast_parser::parse_single_message(const char* buffer, std::size_t remaining, ParsedPacket& out) {
    // Parse header first
    md_header header;
    std::memcpy(&header, buffer, sizeof(md_header));

    out.msg_type = header.msg_type;
    out.seq_num = header.seq_num;

    // Use header.length to determine message size
    uint16_t msg_len = header.length;

    // Sanity check
    if (msg_len < sizeof(md_header) || msg_len > remaining) {
        std::cerr << "Invalid message length: " << msg_len << " (remaining: " << remaining << ")" << std::endl;
        return 0;
    }

    // Parse body based on message type
    switch (header.msg_type) {
        case MSG_TYPE::NEW_ORDER:
            if (msg_len >= sizeof(new_order)) {
                new_order msg;
                std::memcpy(&msg, buffer, sizeof(new_order));
                out.message = msg;
            }
            break;

        case MSG_TYPE::DELETE_ORDER:
            if (msg_len >= sizeof(delete_order)) {
                delete_order msg;
                std::memcpy(&msg, buffer, sizeof(delete_order));
                out.message = msg;
            }
            break;

        case MSG_TYPE::MODIFY_ORDER:
            if (msg_len >= sizeof(modify_order)) {
                modify_order msg;
                std::memcpy(&msg, buffer, sizeof(modify_order));
                out.message = msg;
            }
            break;

        case MSG_TYPE::TRADE:
            if (msg_len >= sizeof(trade)) {
                trade msg;
                std::memcpy(&msg, buffer, sizeof(trade));
                out.message = msg;
            }
            break;

        case MSG_TYPE::TRADE_SUMMARY:
            if (msg_len >= sizeof(trade_summary)) {
                trade_summary msg;
                std::memcpy(&msg, buffer, sizeof(trade_summary));
                out.message = msg;
            }
            break;

        case MSG_TYPE::SNAPSHOT_INFO:
            if (msg_len >= sizeof(snapshot_info)) {
                snapshot_info msg;
                std::memcpy(&msg, buffer, sizeof(snapshot_info));
                out.message = msg;
            }
            break;

        case MSG_TYPE::HEARTBEAT:
            // No body for heartbeat
            out.message = std::monostate{};
            break;

        default:
            out.message = std::monostate{};
            break;
    }

    return msg_len;
}