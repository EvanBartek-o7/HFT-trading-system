#include "mcast_parser.hpp"
#include <cstring>
#include <iostream>

mcast_parser::mcast_parser(const std::string& mcast_ip, int flag)
{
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

std::size_t mcast_parser::parse_snapshot_info(const char* buffer, std::size_t remaining, snapshot_info& out) {
    // Need at least enough space for the complete snapshot_info struct
    if (!buffer || remaining < sizeof(snapshot_info)) {
        return 0;
    }

    // Parse header first to validate
    md_header header;
    std::memcpy(&header, buffer, sizeof(md_header));

    // Verify this is actually a snapshot_info message
    if (header.msg_type != MSG_TYPE::SNAPSHOT_INFO) {
        std::cerr << "Expected SNAPSHOT_INFO message type, got: " 
                  << static_cast<int>(header.msg_type) << std::endl;
        return 0;
    }

    // Sanity check on length
    uint16_t msg_len = header.length;
    if (msg_len < sizeof(snapshot_info) || msg_len > remaining) {
        std::cerr << "Invalid snapshot_info message length: " << msg_len 
                  << " (remaining: " << remaining << ")" << std::endl;
        return 0;
    }

    // Copy the entire snapshot_info struct
    std::memcpy(&out, buffer, sizeof(snapshot_info));

    return msg_len;
}

// Parse multiple snapshot_info messages from a packet buffer
std::vector<snapshot_info> mcast_parser::parse_snapshot_packet(const char* buffer, std::size_t length) {
    std::vector<snapshot_info> snapshots;

    if (!buffer || length < sizeof(snapshot_info)) {
        return snapshots;
    }

    std::size_t offset = 0;

    while (offset < length) {
        std::size_t remaining = length - offset;

        // Need at least a complete snapshot_info struct
        if (remaining < sizeof(snapshot_info)) {
            break;
        }

        snapshot_info snapshot;
        std::size_t consumed = parse_snapshot_info(buffer + offset, remaining, snapshot);

        if (consumed == 0) {
            // Parse error, skip rest of packet
            break;
        }

        snapshots.push_back(snapshot);
        offset += consumed;
    }

    return snapshots;
}