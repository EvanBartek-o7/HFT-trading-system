#include <iostream>
#include "md_parser.hpp"

inline const char* side_to_str(SIDE s) {
    return (s == SIDE::BUY) ? "BUY" : "SELL";
}

inline bool valid_magic(uint64_t m) {
    return m == MAGIC_NUMBER || m == SNAPSHOT_MAGIC_NUMBER;
}

inline bool valid_msg_type(MSG_TYPE t) {
    return static_cast<uint8_t>(t) <=
           static_cast<uint8_t>(MSG_TYPE::SNAPSHOT_INFO);
}

// ----- Validation -----

bool validate_header(const char* buf, size_t len) {
    if (len < sizeof(md_header)){
        std::cout <<"header error" << std::endl;
        return false;
    }

    const md_header* hdr =
        reinterpret_cast<const md_header*>(buf);

    if (hdr->magic_number != MAGIC_NUMBER){
        std::cout <<"magic error" << std::endl;
        return false;
    }

    if (hdr->length != len){
        std::cout <<"header length error " << std::endl;
        return false;
    }

    if (!valid_msg_type(hdr->msg_type))
        return false;

    return true;
}

// ----- Simple handlers -----

static void handle_heartbeat(const md_header& h) {
    std::cout << "[HEARTBEAT] seq=" << h.seq_num
              << " ts=" << h.timestamp << "\n";
}

static void handle_new_order(const new_order& o) {
    std::cout << "[NEW_ORDER] seq=" << o.header.seq_num
              << " order_id=" << o.order_id
              << " symbol=" << o.symbol
              << " side=" << side_to_str(o.side)
              << " qty=" << o.quantity
              << " px=" << o.price
              << " flags=" << unsigned(o.flags)
              << "\n";
}

static void handle_delete_order(const delete_order& o) {
    std::cout << "[DELETE_ORDER] seq=" << o.header.seq_num
              << " order_id=" << o.order_id << "\n";
}

static void handle_modify_order(const modify_order& o) {
    std::cout << "[MODIFY_ORDER] seq=" << o.header.seq_num
              << " order_id=" << o.order_id
              << " side=" << side_to_str(o.side)
              << " qty=" << o.quantity
              << " px=" << o.price << "\n";
}

static void handle_trade(const trade& t) {
    std::cout << "[TRADE] seq=" << t.header.seq_num
              << " order_id=" << t.order_id
              << " qty=" << t.quantity
              << " px=" << t.price << "\n";
}

static void handle_trade_summary(const trade_summary& t) {
    std::cout << "[TRADE_SUMMARY] seq=" << t.header.seq_num
              << " symbol=" << t.symbol
              << " aggressor=" << side_to_str(t.aggressor_side)
              << " total_qty=" << t.total_quantity
              << " last_px=" << t.last_price << "\n";
}

static void handle_snapshot_info(const snapshot_info& s) {
    std::cout << "[SNAPSHOT_INFO] seq=" << s.header.seq_num
              << " symbol=" << s.symbol
              << " bids=" << s.bid_count
              << " asks=" << s.ask_count
              << " last_md_seq=" << s.last_md_seq_num << "\n";
}

// ---main--
void parse_md_packet(const char* buf, size_t len) {
    // 1. Basic size check
    if (len < sizeof(md_header)) {
        return;
    }

    const md_header* hdr = reinterpret_cast<const md_header*>(buf);

    // 2. Magic number check
    if (!valid_magic(hdr->magic_number)) {
        return;
    }

    // 3. Length check
    if (hdr->length != len || hdr->length > MAX_MSG_SIZE) {
        return;
    }

    // 4. Message type check
    if (!valid_msg_type(hdr->msg_type)) {
        return;
    }

    // 5. Dispatch by message type
    switch (hdr->msg_type) {

        case MSG_TYPE::HEARTBEAT:
            // nothing beyond header
            handle_heartbeat(*hdr);
            break;

        case MSG_TYPE::NEW_ORDER: {
            if (len < sizeof(new_order)) return;
            const new_order* msg =
                reinterpret_cast<const new_order*>(buf);
            handle_new_order(*msg);
            break;
        }

        case MSG_TYPE::DELETE_ORDER: {
            if (len < sizeof(delete_order)) return;
            const delete_order* msg =
                reinterpret_cast<const delete_order*>(buf);
            handle_delete_order(*msg);
            break;
        }

        case MSG_TYPE::MODIFY_ORDER: {
            if (len < sizeof(modify_order)) return;
            const modify_order* msg =
                reinterpret_cast<const modify_order*>(buf);
            handle_modify_order(*msg);
            break;
        }

        case MSG_TYPE::TRADE: {
            if (len < sizeof(trade)) return;
            const trade* msg =
                reinterpret_cast<const trade*>(buf);
            handle_trade(*msg);
            break;
        }

        case MSG_TYPE::TRADE_SUMMARY: {
            if (len < sizeof(trade_summary)) return;
            const trade_summary* msg =
                reinterpret_cast<const trade_summary*>(buf);
            handle_trade_summary(*msg);
            break;
        }

        case MSG_TYPE::SNAPSHOT_INFO: {
            if (len < sizeof(snapshot_info)) return;
            const snapshot_info* msg =
                reinterpret_cast<const snapshot_info*>(buf);
            handle_snapshot_info(*msg);
            break;
        }

        default:
            // unreachable if validated
            break;
    }
}

