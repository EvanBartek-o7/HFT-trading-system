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

std::vector<ParsedPacket> mcast_parser::parse_snapshot_packet(const char* buffer, std::size_t length) {
    std::vector<ParsedPacket> result;
    
    if (!buffer || length < sizeof(snapshot_info)) {
        return result;
    }

    std::size_t offset = 0;

    // Step 1: Parse the snapshot_info header
    if (length - offset < sizeof(snapshot_info)) {
        return result;
    }

    // Parse and store snapshot_info
    std::memcpy(&curr_snap_info, buffer + offset, sizeof(snapshot_info));
    
    // Verify it's actually a SNAPSHOT_INFO message
    if (curr_snap_info.header.msg_type != MSG_TYPE::SNAPSHOT_INFO) {
        std::cerr << "Expected SNAPSHOT_INFO message type, got: " 
                  << static_cast<int>(curr_snap_info.header.msg_type) << std::endl;
        return result;
    }

    offset += curr_snap_info.header.length;

    // If this is a NEW snapshot (not continuing a previous one), clear snap_out
    if (!_is_processing_snap) {
        snap_out.clear();
    }

    // Step 2: Parse the rest of the messages (new_order, delete_order, modify_order, trade)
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

        snap_out.push_back(packet);  // Add to snap_out directly
        offset += consumed;
    }

    // Step 3: Check if we've reached the last_md_seq_num from snapshot_info
    uint32_t target_seq_num = curr_snap_info.last_md_seq_num;
    bool found_target_seq = false;

    for (const auto& msg : snap_out) {
        if (msg.seq_num == target_seq_num) {
            found_target_seq = true;
            break;
        }
    }

    // Step 4: Set processing flag based on whether we found the target sequence
    if (!found_target_seq) {
        _is_processing_snap = true;
    } else {
        _is_processing_snap = false;
    }

    // Return a copy of snap_out
    result = snap_out;
    return result;
}