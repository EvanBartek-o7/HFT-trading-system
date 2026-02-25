/**
 * oe_test.cpp — standalone smoke-test for OrderEntryClient
 *
 * Build:
 *   make
 *
 * Run (credentials via environment):
 *   OE_USERNAME=foo OE_PASSWORD=bar OE_CLIENT_ID=42 ./oe_test 192.168.13.13
 *
 * Or set credentials explicitly in the source below.
 */

#include "oe_client.hpp"
#include <iostream>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <local_ip>\n";
        return 1;
    }

    OrderEntryClient client;

    // Optional: override credentials explicitly instead of using env vars.
    // client.setCredentials("myuser", "mypassword", 42);

    // ── Wire up callbacks ─────────────────────────────────────────────────────
    client.callbacks.on_ack = [](const order_ack& msg) {
        std::cout << "  [CB] ACK  order_id=" << msg.order_id
                  << " exch_order_id=" << msg.exch_order_id << "\n";
    };
    client.callbacks.on_reject = [](const order_reject& msg) {
        std::cout << "  [CB] REJECT order_id=" << msg.order_id
                  << " reason=" << static_cast<int>(msg.reject_reason) << "\n";
    };
    client.callbacks.on_fill = [](const order_fill& msg) {
        std::cout << "  [CB] FILL order_id=" << msg.order_id
                  << " qty=" << msg.quantity
                  << " price=" << msg.price << "\n";
    };
    client.callbacks.on_closed = [](const order_closed& msg) {
        std::cout << "  [CB] CLOSED order_id=" << msg.order_id << "\n";
    };
    client.callbacks.on_error = [](const error_message& msg) {
        std::cout << "  [CB] ERROR code=" << static_cast<int>(msg.error_code) << "\n";
    };

    // ── Step 1: Connect & login ───────────────────────────────────────────────
    std::cout << "=== Connecting to exchange ===\n";
    if (!client.connect(argv[1])) {
        std::cerr << "Failed to connect/login\n";
        return 1;
    }
    std::cout << "Logged in. session_id=" << client.sessionId() << "\n\n";

    // ── Step 2: Send a new order ──────────────────────────────────────────────
    std::cout << "=== Sending new order (BUY 10 @ 100) ===\n";
    uint64_t oid = client.sendNewOrder(
        /*symbol=*/   1,
        /*side=*/     SIDE::BUY,
        /*quantity=*/ 10,
        /*price=*/    100
    );

    if (oid == 0) {
        std::cerr << "sendNewOrder failed\n";
        return 1;
    }
    std::cout << "Order submitted with order_id=" << oid << "\n\n";

    // ── Step 3: Wait for responses ────────────────────────────────────────────
    std::cout << "=== Waiting for responses (2s) ===\n";
    client.drainResponses(2000);

    // ── Step 4: Print order state ─────────────────────────────────────────────
    std::cout << "\n=== Order state after responses ===\n";
    const TrackedOrder* order = client.getOrder(oid);
    if (order) {
        std::cout << "order_id="  << order->order_id
                  << " exch_id=" << order->exch_order_id
                  << " symbol="  << order->symbol
                  << " qty_rem=" << order->remaining_qty
                  << " price="   << order->price
                  << " state=";
        switch (order->state) {
            case OrderState::PENDING:          std::cout << "PENDING\n";           break;
            case OrderState::LIVE:             std::cout << "LIVE\n";              break;
            case OrderState::PARTIALLY_FILLED: std::cout << "PARTIALLY_FILLED\n"; break;
            case OrderState::FILLED:           std::cout << "FILLED\n";            break;
            case OrderState::CANCELLED:        std::cout << "CANCELLED\n";         break;
            case OrderState::REJECTED:         std::cout << "REJECTED\n";          break;
        }
    } else {
        std::cout << "Order not found in tracker (unexpected)\n";
    }

    // ── Step 5: Cancel the order if it's still live ───────────────────────────
    if (order && order->state == OrderState::LIVE) {
        std::cout << "\n=== Cancelling live order ===\n";
        client.sendDeleteOrder(oid);
        client.drainResponses(1000);
    }

    // ── Step 6: Disconnect ────────────────────────────────────────────────────
    std::cout << "\n=== Disconnecting ===\n";
    client.disconnect();
    std::cout << "Done.\n";

    return 0;
}