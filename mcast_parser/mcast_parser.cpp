#include "mcast_parser.hpp"
#include <cstring>

mcast_parser::mcast_parser(const std::string& mcast_ip, int flag)
    : multicast_ip_(mcast_ip),
      is_snapshot_(flag)
{
    clear_dgram();
}

void mcast_parser::parse_dgram(const char* buffer, std::size_t length)
{
    clear_dgram();

    if (!buffer || length < sizeof(md_header)) {
        return;
    }

    // Parse header first
    std::memcpy(&header, buffer, sizeof(md_header));

    // Parse body based on message type
    switch (header.msg_type) {
        case MSG_TYPE::NEW_ORDER:
            if (length >= sizeof(new_order)) {
                std::memcpy(&new_order_msg, buffer, sizeof(new_order));
            }
            break;
        case MSG_TYPE::DELETE_ORDER:
            if (length >= sizeof(delete_order)) {
                std::memcpy(&delete_order_msg, buffer, sizeof(delete_order));
            }
            break;
        case MSG_TYPE::MODIFY_ORDER:
            if (length >= sizeof(modify_order)) {
                std::memcpy(&modify_order_msg, buffer, sizeof(modify_order));
            }
            break;
        case MSG_TYPE::TRADE:
            if (length >= sizeof(trade)) {
                std::memcpy(&trade_msg, buffer, sizeof(trade));
            }
            break;
        case MSG_TYPE::TRADE_SUMMARY:
            if (length >= sizeof(trade_summary)) {
                std::memcpy(&trade_summary_msg, buffer, sizeof(trade_summary));
            }
            break;
        case MSG_TYPE::SNAPSHOT_INFO:
            if (length >= sizeof(snapshot_info)) {
                std::memcpy(&snapshot_info_msg, buffer, sizeof(snapshot_info));
            }
            break;
        case MSG_TYPE::HEARTBEAT:
        default:
            break;
    }
}

void mcast_parser::clear_dgram()
{
    std::memset(buffer_, 0, sizeof(buffer_));
    std::memset(&header, 0, sizeof(md_header));
    std::memset(&new_order_msg, 0, sizeof(new_order));
    std::memset(&delete_order_msg, 0, sizeof(delete_order));
    std::memset(&modify_order_msg, 0, sizeof(modify_order));
    std::memset(&trade_msg, 0, sizeof(trade));
    std::memset(&trade_summary_msg, 0, sizeof(trade_summary));
    std::memset(&snapshot_info_msg, 0, sizeof(snapshot_info));
}