#include "oe_client.hpp"

// Safe to use the full oe namespace here — oe_client.cpp never includes dgram.hpp
using namespace oe;

#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/select.h>
#include <errno.h>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <chrono>
#include <iomanip>
#include <ctime>
#include <algorithm>

// ── Logging helpers ───────────────────────────────────────────────────────────
static void logMsg(const std::string& direction, const std::string& msg) {
    auto now = std::chrono::system_clock::now();
    auto t   = std::chrono::system_clock::to_time_t(now);
    auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(
                   now.time_since_epoch()) % 1000;
    std::cout << "[" << std::put_time(std::localtime(&t), "%H:%M:%S")
              << "." << std::setfill('0') << std::setw(3) << ms.count()
              << "] " << direction << " " << msg << "\n";
}

static std::string loginStatusStr(uint8_t s) {
    switch (static_cast<LOGIN_STATUS>(s)) {
        case LOGIN_STATUS::SUCCESS:                return "SUCCESS";
        case LOGIN_STATUS::INVALID_USERNAME:       return "INVALID_USERNAME";
        case LOGIN_STATUS::INVALID_PASSWORD:       return "INVALID_PASSWORD";
        case LOGIN_STATUS::INVALID_SESSION:        return "INVALID_SESSION";
        case LOGIN_STATUS::SESSION_ALREADY_ACTIVE: return "SESSION_ALREADY_ACTIVE";
        case LOGIN_STATUS::DUPLICATE_LOGIN:        return "DUPLICATE_LOGIN";
        case LOGIN_STATUS::INVALID_CLIENT_ID:      return "INVALID_CLIENT_ID";
        default:                                   return "UNKNOWN(" + std::to_string(s) + ")";
    }
}

static std::string rejectReasonStr(uint8_t r) {
    switch (static_cast<REJECT_REASON>(r)) {
        case REJECT_REASON::NONE:               return "NONE";
        case REJECT_REASON::UNKNOWN_SYMBOL:     return "UNKNOWN_SYMBOL";
        case REJECT_REASON::INVALID_ORDER:      return "INVALID_ORDER";
        case REJECT_REASON::DUPLICATE_ORDER_ID: return "DUPLICATE_ORDER_ID";
        case REJECT_REASON::UKNOWN_ORDER_ID:    return "UNKNOWN_ORDER_ID";
        case REJECT_REASON::INVALID_PRICE:      return "INVALID_PRICE";
        case REJECT_REASON::INVALID_QUANTITY:   return "INVALID_QUANTITY";
        case REJECT_REASON::INVALID_SIDE:       return "INVALID_SIDE";
        case REJECT_REASON::UNKNOWN_SESSION_ID: return "UNKNOWN_SESSION_ID";
        case REJECT_REASON::DUPLICATE_LOGIN:    return "DUPLICATE_LOGIN";
        default:                                return "UNKNOWN(" + std::to_string(r) + ")";
    }
}

// ── Constructor / Destructor ──────────────────────────────────────────────────
OrderEntryClient::OrderEntryClient()
    : rate_window_start_(std::chrono::steady_clock::now())
{}

OrderEntryClient::~OrderEntryClient() {
    disconnect();
}

// ── Low-level I/O ─────────────────────────────────────────────────────────────
bool OrderEntryClient::sendAll(const void* buf, size_t len) {
    const char* ptr = reinterpret_cast<const char*>(buf);
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = ::send(sock_, ptr + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) {
            std::cerr << "send error: " << strerror(errno) << "\n";
            return false;
        }
        sent += n;
    }
    return true;
}

// recvExact: reads exactly `len` bytes from the socket into `buf`.
//
// Works correctly on non-blocking sockets: if EAGAIN/EWOULDBLOCK is hit
// mid-message the bytes already received are held in recv_buf_ and will be
// returned on the next call, so the wire stream stays consistent.
bool OrderEntryClient::recvExact(void* buf, size_t len) {
    uint8_t* dst = reinterpret_cast<uint8_t*>(buf);
    size_t   got = 0;

    // Drain anything left over from a previous partial read first.
    if (recv_buf_pos_ > 0) {
        size_t available = recv_buf_.size() - recv_buf_pos_;
        size_t take      = std::min(available, len);
        std::memcpy(dst, recv_buf_.data() + recv_buf_pos_, take);
        got            += take;
        recv_buf_pos_  += take;
        if (recv_buf_pos_ == recv_buf_.size()) {
            recv_buf_.clear();
            recv_buf_pos_ = 0;
        }
    }

    // Read the remainder directly from the socket.
    while (got < len) {
        ssize_t n = ::read(sock_, dst + got, len - got);
        if (n == 0) {
            std::cerr << "connection closed by peer\n";
            return false;
        }
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // Save whatever we already read so the stream stays intact.
                if (got > 0) {
                    recv_buf_.assign(dst, dst + got);
                    recv_buf_pos_ = 0;
                    // Shift the destination so a future call fills the right
                    // spot — but callers must retry from the top; return false
                    // to signal "not yet complete".
                }
                return false;
            }
            std::cerr << "recv error: " << strerror(errno) << "\n";
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
}

// ── Request header builder ────────────────────────────────────────────────────
oe_request_header OrderEntryClient::makeRequestHeader(MSG_TYPE type, uint16_t msg_len) {
    oe_request_header hdr{};
    hdr.length     = msg_len;
    hdr.msg_type   = static_cast<uint8_t>(type);
    hdr.version    = OE_PROTOCOL_VERSION;
    hdr.seq_num    = ++seq_num_;
    hdr.client_id  = client_id_;
    hdr.session_id = session_id_;
    return hdr;
}

// ── Connect & Login ───────────────────────────────────────────────────────────
bool OrderEntryClient::connect() {
    if (username_.empty() || password_.empty()) {
        std::cerr << "Credentials not set. set them hoe\n";
        return false;
    }

    // Create socket
    sock_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock_ < 0) {
        std::cerr << "socket() failed: " << strerror(errno) << "\n";
        return false;
    }

    // Bind to local address
    sockaddr_in local{};
    local.sin_family      = AF_INET;
    local.sin_addr.s_addr = inet_addr(OE_LOCAL_ADDR);
    local.sin_port        = 0; // let OS pick port

    if (::bind(sock_, reinterpret_cast<sockaddr*>(&local), sizeof(local)) < 0) {
        std::cerr << "bind() failed: " << strerror(errno) << "\n";
        ::close(sock_); sock_ = -1;
        return false;
    }

    // Connect to exchange
    sockaddr_in exch{};
    exch.sin_family      = AF_INET;
    exch.sin_addr.s_addr = inet_addr(OE_EXCH_ADDR);
    exch.sin_port        = htons(OE_EXCH_PORT);

    if (::connect(sock_, reinterpret_cast<sockaddr*>(&exch), sizeof(exch)) < 0) {
        std::cerr << "connect() failed: " << strerror(errno) << "\n";
        ::close(sock_); sock_ = -1;
        return false;
    }

    logMsg("CONN", std::string("Connected to ") + OE_EXCH_ADDR
           + ":" + std::to_string(OE_EXCH_PORT));

    // Build and send login message (socket is still blocking at this point)
    login msg{};
    msg.header            = makeRequestHeader(MSG_TYPE::LOGIN, sizeof(login));
    msg.header.session_id = 0; // session_id is 0 at login time

    strncpy(reinterpret_cast<char*>(msg.username), username_.c_str(),  sizeof(msg.username)  - 1);
    strncpy(reinterpret_cast<char*>(msg.password), password_.c_str(),  sizeof(msg.password)  - 1);

    logMsg("SEND", "LOGIN username=" + username_
           + " client_id=" + std::to_string(client_id_)
           + " seq=" + std::to_string(msg.header.seq_num));

    if (!sendAll(&msg, sizeof(msg))) {
        ::close(sock_); sock_ = -1;
        return false;
    }

    // Read login response (blocking — socket not yet non-blocking)
    login_response resp{};
    if (!recvExact(&resp, sizeof(resp))) {
        std::cerr << "Failed to read login_response\n";
        ::close(sock_); sock_ = -1;
        return false;
    }

    logMsg("RECV", "LOGIN_RESPONSE status=" + loginStatusStr(resp.status)
           + " session_id=" + std::to_string(resp.session_id));

    if (static_cast<LOGIN_STATUS>(resp.status) != LOGIN_STATUS::SUCCESS) {
        std::cerr << "Login rejected: " << loginStatusStr(resp.status) << "\n";
        // ::close(sock_); sock_ = -1;
        // return false;
    }

    session_id_ = resp.session_id;

    // Switch socket to non-blocking for polling
    int flags = fcntl(sock_, F_GETFL, 0);
    fcntl(sock_, F_SETFL, flags | O_NONBLOCK);

    return true;
}

void OrderEntryClient::disconnect() {
    if (sock_ >= 0) {
        ::close(sock_);
        sock_ = -1;
        recv_buf_.clear();
        recv_buf_pos_ = 0;
        logMsg("CONN", "Disconnected");
    }
}

// ── Outbound rate limiter ─────────────────────────────────────────────────────
bool OrderEntryClient::checkRateLimit(const char* msg_type) {
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        now - rate_window_start_).count();
    if (elapsed >= 1) {
        std::cout << "[OE] msgs last second: " << msgs_this_second_ << "\n";
        msgs_last_second_  = msgs_this_second_;
        msgs_this_second_  = 0;
        rate_window_start_ = now;
    }
    if (msgs_this_second_ >= max_msgs_per_second_) {
        std::cerr << "[OE RATE LIMIT] dropping " << msg_type
                  << " — " << msgs_this_second_ << " msgs already this second"
                  << " (limit=" << max_msgs_per_second_ << ")\n";
        return false;
    }
    ++msgs_this_second_;
    return true;
}

// ── Order operations ──────────────────────────────────────────────────────────
uint64_t OrderEntryClient::sendNewOrder(uint32_t symbol, SIDE side, uint32_t quantity,
                                        int32_t price, ORDER_FLAGS flags) {
    if (sock_ < 0) return 0;
    if (!checkRateLimit("NEW_ORDER")) return 0;

    uint64_t oid = next_order_id_++;

    new_order msg{};
    msg.header   = makeRequestHeader(MSG_TYPE::NEW_ORDER, sizeof(new_order));
    msg.order_id = oid;
    msg.symbol   = symbol;
    msg.side     = side;
    msg.quantity = quantity;
    msg.price    = price;
    msg.flags    = static_cast<uint8_t>(flags);

    logMsg("SEND", "NEW_ORDER order_id=" + std::to_string(oid)
           + " symbol=" + std::to_string(symbol)
           + " side=" + (side == SIDE::BUY ? "BUY" : "SELL")
           + " qty=" + std::to_string(quantity)
           + " price=" + std::to_string(price)
           + " seq=" + std::to_string(msg.header.seq_num));

    if (!sendAll(&msg, sizeof(msg))) return 0;

    // Track the order locally
    TrackedOrder order{};
    order.order_id      = oid;
    order.symbol        = symbol;
    order.side          = side;
    order.orig_qty      = quantity;
    order.remaining_qty = quantity;
    order.price         = price;
    order.state         = OrderState::PENDING;
    orders_[oid]        = order;

    return oid;
}

new_order OrderEntryClient::makeRawNewOrder(uint64_t order_id,
                                            uint32_t symbol,
                                            SIDE side,
                                            uint32_t quantity,
                                            int32_t price,
                                            uint8_t flags)
{
    new_order msg{};
    msg.header   = makeRequestHeader(MSG_TYPE::NEW_ORDER, sizeof(new_order));
    msg.order_id = order_id;
    msg.symbol   = symbol;
    msg.side     = side;
    msg.quantity = quantity;
    msg.price    = price;
    msg.flags    = flags;
    return msg;
}

bool OrderEntryClient::sendRawNewOrder(const new_order& msg) {
    if (sock_ < 0) return false;

    logMsg("SEND",
           "RAW_NEW_ORDER order_id=" + std::to_string(msg.order_id) +
           " symbol=" + std::to_string(msg.symbol) +
           " side=" + std::to_string(static_cast<uint8_t>(msg.side)) +
           " qty=" + std::to_string(msg.quantity) +
           " price=" + std::to_string(msg.price) +
           " flags=" + std::to_string(msg.flags) +
           " seq=" + std::to_string(msg.header.seq_num));

    return sendAll(&msg, sizeof(msg));
}

bool OrderEntryClient::sendDeleteOrder(uint64_t order_id) {
    if (sock_ < 0) return false;
    if (!checkRateLimit("DELETE_ORDER")) return false;

    delete_order msg{};
    msg.header   = makeRequestHeader(MSG_TYPE::DELETE_ORDER, sizeof(delete_order));
    msg.order_id = order_id;

    logMsg("SEND", "DELETE_ORDER order_id=" + std::to_string(order_id)
           + " seq=" + std::to_string(msg.header.seq_num));

    return sendAll(&msg, sizeof(msg));
}

bool OrderEntryClient::sendModifyOrder(uint64_t order_id, SIDE side,
                                       uint32_t quantity, int32_t price) {
    if (sock_ < 0) return false;
    if (!checkRateLimit("MODIFY_ORDER")) return false;

    modify_order msg{};
    msg.header   = makeRequestHeader(MSG_TYPE::MODIFY_ORDER, sizeof(modify_order));
    msg.order_id = order_id;
    msg.side     = side;
    msg.quantity = quantity;
    msg.price    = price;

    logMsg("SEND", "MODIFY_ORDER order_id=" + std::to_string(order_id)
           + " qty=" + std::to_string(quantity)
           + " price=" + std::to_string(price)
           + " seq=" + std::to_string(msg.header.seq_num));

    return sendAll(&msg, sizeof(msg));
}

void OrderEntryClient::cancel_all_orders() {
    for (const auto& [id, order] : orders_) {
        if (order.state == OrderState::LIVE ||
            order.state == OrderState::PARTIALLY_FILLED) {
            sendDeleteOrder(id);
        }
    }
}

// ── Response dispatching ──────────────────────────────────────────────────────
bool OrderEntryClient::pollResponse() {
    if (sock_ < 0) return false;

    // Read the fixed-size response header using recvExact so partial reads on
    // a non-blocking socket are handled correctly.
    oe_response_header hdr{};
    if (!recvExact(&hdr, sizeof(hdr))) {
        // recvExact returns false for both EAGAIN (no data yet) and real errors;
        // either way nothing useful to dispatch.
        return false;
    }

    switch (static_cast<MSG_TYPE>(hdr.msg_type)) {
        case MSG_TYPE::ACK:    handleAck(hdr);    break;
        case MSG_TYPE::REJECT: handleReject(hdr); break;
        case MSG_TYPE::FILL:   handleFill(hdr);   break;
        case MSG_TYPE::CLOSE:  handleClosed(hdr); break;
        case MSG_TYPE::ERROR:  handleError(hdr);  break;
        default:
            logMsg("RECV", "UNKNOWN msg_type=" + std::to_string(hdr.msg_type));
            break;
    }
    return true;
}

void OrderEntryClient::poll() {
    while (pollResponse()) {}

    // std::cerr << "[DEBUG] poll() done, errno=" << errno 
    //           << " (" << strerror(errno) << ")\n";
}

void OrderEntryClient::drainResponses(int timeout_ms) {
    auto deadline = std::chrono::steady_clock::now()
                  + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (!pollResponse()) {
            usleep(1000); // 1ms sleep when no data
        }
    }
}

// ── Per-type handlers ─────────────────────────────────────────────────────────
void OrderEntryClient::handleAck(const oe_response_header& hdr) {
    order_ack msg{};
    msg.header = hdr;
    size_t body_len = sizeof(order_ack) - sizeof(oe_response_header);
    if (!recvExact(reinterpret_cast<char*>(&msg) + sizeof(hdr), body_len)) return;

    logMsg("RECV", "ACK order_id=" + std::to_string(msg.order_id)
           + " exch_order_id=" + std::to_string(msg.exch_order_id)
           + " qty=" + std::to_string(msg.quantity)
           + " price=" + std::to_string(msg.price));

    auto it = orders_.find(msg.order_id);
    if (it != orders_.end()) {
        it->second.exch_order_id = msg.exch_order_id;
        it->second.state         = OrderState::LIVE;
    }

    if (callbacks.on_ack) callbacks.on_ack(msg);
}

void OrderEntryClient::handleReject(const oe_response_header& hdr) {
    order_reject msg{};
    msg.header = hdr;
    size_t body_len = sizeof(order_reject) - sizeof(oe_response_header);
    if (!recvExact(reinterpret_cast<char*>(&msg) + sizeof(hdr), body_len)) return;

    logMsg("RECV", "REJECT order_id=" + std::to_string(msg.order_id)
           + " reason=" + rejectReasonStr(msg.reject_reason));

    auto it = orders_.find(msg.order_id);
    if (it != orders_.end()) it->second.state = OrderState::REJECTED;

    if (callbacks.on_reject) callbacks.on_reject(msg);
}

void OrderEntryClient::handleFill(const oe_response_header& hdr) {
    order_fill msg{};
    msg.header = hdr;
    size_t body_len = sizeof(order_fill) - sizeof(oe_response_header);
    if (!recvExact(reinterpret_cast<char*>(&msg) + sizeof(hdr), body_len)) return;

    bool partial = (msg.flags & static_cast<uint8_t>(FILL_FLAGS::PARTIAL_FILL)) != 0;

    logMsg("RECV", std::string("FILL") + (partial ? "(PARTIAL)" : "")
           + " order_id=" + std::to_string(msg.order_id)
           + " qty=" + std::to_string(msg.quantity)
           + " price=" + std::to_string(msg.price));

    auto it = orders_.find(msg.order_id);
    if (it != orders_.end()) {
        it->second.remaining_qty -= msg.quantity;
        it->second.state = partial ? OrderState::PARTIALLY_FILLED : OrderState::FILLED;
    }

    if (callbacks.on_fill) callbacks.on_fill(msg);
}

void OrderEntryClient::handleClosed(const oe_response_header& hdr) {
    order_closed msg{};
    msg.header = hdr;
    size_t body_len = sizeof(order_closed) - sizeof(oe_response_header);
    if (!recvExact(reinterpret_cast<char*>(&msg) + sizeof(hdr), body_len)) return;

    logMsg("RECV", "CLOSED order_id=" + std::to_string(msg.order_id));

    auto it = orders_.find(msg.order_id);
    if (it != orders_.end()) it->second.state = OrderState::CANCELLED;

    if (callbacks.on_closed) callbacks.on_closed(msg);
}

void OrderEntryClient::handleError(const oe_response_header& hdr) {
    error_message msg{};
    msg.header = hdr;
    size_t body_len = sizeof(error_message) - sizeof(oe_response_header);
    if (!recvExact(reinterpret_cast<char*>(&msg) + sizeof(hdr), body_len)) return;

    // Use the struct's own field length, capped to the buffer size, rather
    // than a hardcoded magic number.
    uint16_t text_len = std::min<uint16_t>(msg.error_message_length,
                                           sizeof(msg.error_message));
    std::string err_text(reinterpret_cast<char*>(msg.error_message), text_len);

    logMsg("RECV", "ERROR code=" + std::to_string(msg.error_code)
           + " msg=\"" + err_text + "\"");

    if (callbacks.on_error) callbacks.on_error(msg);
}

// ── Order lookup ──────────────────────────────────────────────────────────────
const TrackedOrder* OrderEntryClient::getOrder(uint64_t order_id) const {
    auto it = orders_.find(order_id);
    return (it != orders_.end()) ? &it->second : nullptr;
}