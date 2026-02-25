#pragma once

#include "oe_protocol.H"
#include <string>
#include <functional>
#include <cstdint>
#include <map>
#include <vector>

// ── Credentials ───────────────────────────────────────────────────────────────
static constexpr const char*    OE_USERNAME  = "YOUR_USERNAME";
static constexpr const char*    OE_PASSWORD  = "YOUR_PASSWORD";
static constexpr uint32_t       OE_CLIENT_ID = 0;

// ── Exchange endpoint ─────────────────────────────────────────────────────────
static constexpr const char*    OE_EXCH_ADDR = "192.168.13.100";
static constexpr uint16_t       OE_EXCH_PORT = 1234;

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

    // Override credentials explicitly (alternative to environment variables).
    void setCredentials(const std::string& username,
                        const std::string& password,
                        uint32_t           client_id);

    // Connect to exchange and perform login.
    // local_addr: the local IP to bind to (e.g. "192.168.13.13")
    // Returns true on successful login.
    bool connect(const std::string& local_addr);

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

    // ── Response polling ──────────────────────────────────────────────────────
    // Reads and dispatches one pending response from the socket (non-blocking).
    // Returns true if a message was processed.
    bool pollResponse();

    // Blocking version — drains responses for up to timeout_ms milliseconds.
    void drainResponses(int timeout_ms = 100);

    // ── Order tracking ────────────────────────────────────────────────────────
    const std::map<uint64_t, TrackedOrder>& orders() const { return orders_; }
    const TrackedOrder* getOrder(uint64_t order_id) const;

    // ── Callbacks ─────────────────────────────────────────────────────────────
    OECallbacks callbacks;

private:
    int      sock_          = -1;
    uint64_t session_id_    = 0;
    uint32_t seq_num_       = 0;
    uint64_t next_order_id_ = 1;

    // Credentials (loaded from env or set explicitly)
    std::string username_;
    std::string password_;
    uint32_t    client_id_ = 0;

    std::map<uint64_t, TrackedOrder> orders_;

    // Receive buffer for reassembly across partial reads
    std::vector<uint8_t> recv_buf_;
    size_t               recv_buf_pos_ = 0;

    // Low-level I/O helpers
    bool sendAll(const void* buf, size_t len);

    // Attempt to read exactly `len` bytes into `buf`.
    // Returns true only if all bytes were read.
    // On a non-blocking socket a partial read leaves the socket in a
    // consistent state — bytes already consumed are copied back into
    // recv_buf_ for the next call.
    bool recvExact(void* buf, size_t len);

    oe_request_header makeRequestHeader(MSG_TYPE type, uint16_t msg_len);

    // Per-message-type response handlers
    void handleAck    (const oe_response_header& hdr);
    void handleReject (const oe_response_header& hdr);
    void handleFill   (const oe_response_header& hdr);
    void handleClosed (const oe_response_header& hdr);
    void handleError  (const oe_response_header& hdr);

    // Load credentials from environment variables (called in constructor).
    void loadCredentialsFromEnv();
};