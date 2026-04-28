#ifndef OE_CLIENT_HPP
#define OE_CLIENT_HPP
#pragma once

#include "oe_protocol.H"
#include <string>
#include <functional>
#include <cstdint>
#include <map>
#include <vector>
#include <chrono>

// Pull non-conflicting oe types into the global namespace so callers don't
// need the oe:: prefix. Conflicting names (new_order, delete_order,
// modify_order, MSG_TYPE) are left qualified as oe:: to avoid clashes with
// the identically-named market-data structs in dgram.hpp.
using oe::REJECT_REASON;
using oe::LOGIN_STATUS;
using oe::ORDER_FLAGS;
using oe::FILL_FLAGS;
using oe::OE_PROTOCOL_VERSION;
using oe::oe_request_header;
using oe::oe_response_header;
using oe::login;
using oe::login_response;
using oe::order_ack;
using oe::order_reject;
using oe::order_fill;
using oe::order_closed;
using oe::error_message;

// ── Credentials ───────────────────────────────────────────────────────────────
static constexpr const char*    OE_USERNAME  = "group7";
static constexpr const char*    OE_PASSWORD  = "T2JqqnQy";
static constexpr uint32_t       OE_CLIENT_ID = 7;

// ── Exchange endpoint ─────────────────────────────────────────────────────────
static constexpr const char*    OE_EXCH_ADDR = "192.168.13.100";
static constexpr uint16_t       OE_EXCH_PORT = 1234;
static constexpr const char*    OE_LOCAL_ADDR = "192.168.13.12";


// ── Callbacks the caller can set ──────────────────────────────────────────────
struct OECallbacks {
    std::function<void(const order_ack&)>     on_ack;
    std::function<void(const order_reject&)>  on_reject;
    std::function<void(const order_fill&)>    on_fill;
    std::function<void(const order_closed&)>  on_closed;
    std::function<void(const error_message&)> on_error;
};

// ── Order state for internal tracking ────────────────────────────────────────
enum class OrderState { PENDING, LIVE, PARTIALLY_FILLED, FILLED, CANCELLED, REJECTED };

struct TrackedOrder {
    uint64_t   order_id;
    uint64_t   exch_order_id = 0;
    uint32_t   symbol;
    SIDE       side;
    uint32_t   orig_qty;
    uint32_t   remaining_qty;
    int32_t    price;
    OrderState state = OrderState::PENDING;
};

// ── Client class ──────────────────────────────────────────────────────────────
class OrderEntryClient {
public:
    OrderEntryClient();
    ~OrderEntryClient();

    // Disable copy
    OrderEntryClient(const OrderEntryClient&) = delete;
    OrderEntryClient& operator=(const OrderEntryClient&) = delete;

    // Connect to exchange and perform login.
    // Returns true on successful login.
    bool connect();

    // Disconnect and close the socket.
    void disconnect();

    bool isConnected() const { return sock_ >= 0; }
    uint64_t sessionId() const { return session_id_; }

    // ── Order operations ──────────────────────────────────────────────────────
    // Returns order_id on success, 0 on failure.
    uint64_t sendNewOrder(uint32_t symbol, SIDE side, uint32_t quantity,
                          int32_t price, ORDER_FLAGS flags = ORDER_FLAGS::NONE);

    bool sendDeleteOrder(uint64_t order_id);

    bool sendModifyOrder(uint64_t order_id, SIDE side,
                         uint32_t quantity, int32_t price);

    // Cancel all LIVE and PARTIALLY_FILLED orders
    void cancel_all_orders();

    // for error injection testing — sends a possibly malformed new order with the given fields
    oe::new_order makeRawNewOrder(uint64_t order_id,
                                  uint32_t symbol,
                                  SIDE side,
                                  uint32_t quantity,
                                  int32_t price,
                                  uint8_t flags);

    // Sends a pre-built NEW_ORDER message exactly as-is (no tracking, no validation)
    bool sendRawNewOrder(const oe::new_order& msg);

    // ── Response polling ──────────────────────────────────────────────────────
    // Reads and dispatches one pending response from the socket (non-blocking).
    // Returns true if a message was processed.
    bool pollResponse();

    // Continuous polling
    void poll();

    // Blocking version — drains responses for up to timeout_ms milliseconds.
    void drainResponses(int timeout_ms = 100);

    // ── Order tracking ────────────────────────────────────────────────────────
    const std::map<uint64_t, TrackedOrder>& orders() const { return orders_; }
    const TrackedOrder* getOrder(uint64_t order_id) const;

    // ── Callbacks ─────────────────────────────────────────────────────────────
    OECallbacks callbacks;

    // ── Outbound rate limiting ─────────────────────────────────────────────────
    // Counts new + cancel + modify combined against a 1-second rolling window.
    // Default is conservative; call setRateLimit() to tune once logs show the
    // actual throughput.
    void setRateLimit(uint32_t msgs_per_sec) { max_msgs_per_second_ = msgs_per_sec; }

private:
    int      sock_          = -1;
    uint64_t session_id_    = 0;
    uint32_t seq_num_       = 0;
    uint64_t next_order_id_ = 1;

    std::string username_ = OE_USERNAME;
    std::string password_ = OE_PASSWORD;
    uint32_t    client_id_ = OE_CLIENT_ID;

    std::map<uint64_t, TrackedOrder> orders_;

    // Receive buffer for reassembly across partial reads
    std::vector<uint8_t> recv_buf_;
    size_t               recv_buf_pos_ = 0;

    // Rate-limit state
    uint32_t max_msgs_per_second_ = 50;
    uint32_t msgs_this_second_    = 0;
    uint32_t msgs_last_second_    = 0;
    std::chrono::steady_clock::time_point rate_window_start_;

    // Low-level I/O helpers
    bool sendAll(const void* buf, size_t len);
    bool recvExact(void* buf, size_t len);

    // Returns true if the message is within the rate limit; logs and returns
    // false if it would exceed it. Rolls the window and prints the previous
    // second's count when a new second begins.
    bool checkRateLimit(const char* msg_type);

    oe_request_header makeRequestHeader(oe::MSG_TYPE type, uint16_t msg_len);

    // Per-message-type response handlers
    void handleAck    (const oe_response_header& hdr);
    void handleReject (const oe_response_header& hdr);
    void handleFill   (const oe_response_header& hdr);
    void handleClosed (const oe_response_header& hdr);
    void handleError  (const oe_response_header& hdr);
};

#endif // OE_CLIENT_HPP