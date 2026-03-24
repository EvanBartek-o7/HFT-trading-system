#include "oe_client.hpp"

using namespace oe;

#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>
#include <atomic>
#include <iomanip>
#include <chrono>

// ─────────────────────────────────────────────────────────────────────────────
// Simple file logger
// ─────────────────────────────────────────────────────────────────────────────
class Logger {
public:
    explicit Logger(const std::string& path)
        : file_(path, std::ios::out | std::ios::app)
    {
        if (!file_) {
            throw std::runtime_error("Failed to open log file");
        }
    }

    void log(const std::string& msg) {
        auto now = std::chrono::system_clock::now();
        auto t   = std::chrono::system_clock::to_time_t(now);
        auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(
                      now.time_since_epoch()) % 1000;

        file_ << "[" << std::put_time(std::localtime(&t), "%F %T")
              << "." << std::setw(3) << std::setfill('0') << ms.count()
              << "] " << msg << "\n";
        file_.flush();
    }

private:
    std::ofstream file_;
};

// ─────────────────────────────────────────────────────────────────────────────
// Background response pump
// ─────────────────────────────────────────────────────────────────────────────
static void responseThread(OrderEntryClient* client,
                           Logger*,
                           std::atomic<bool>* running)
{
    while (running->load()) {
        if (!client->pollResponse()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────
static SIDE parseSide(const std::string& s) {
    if (s == "BUY" || s == "buy")  return SIDE::BUY;
    if (s == "SELL" || s == "sell") return SIDE::SELL;
    throw std::runtime_error("Invalid side (use BUY or SELL)");
}

static void printHelp() {
    std::cout <<
        "Commands:\n"
        "  new  <symbol> <BUY|SELL> <qty> <price>\n"
        "  newx <order_id> <symbol> <side_raw> <qty> <price> [flags]\n"
        "       (unsafe: allows duplicates / invalid fields)\n"
        "  cancel <order_id>\n"
        "  modify <order_id> <BUY|SELL> <qty> <price>\n"
        "  list\n"
        "  help\n"
        "  quit\n";
}

// ─────────────────────────────────────────────────────────────────────────────
// Main
// ─────────────────────────────────────────────────────────────────────────────
int main() {
    Logger logger("oe_session.log");
    logger.log("=== OE SHELL START ===");

    OrderEntryClient client;

    // ── Callbacks ───────────────────────────────────────────────────────────
    client.callbacks.on_ack = [&](const order_ack& m) {
        logger.log("ACK order_id=" + std::to_string(m.order_id));
    };
    client.callbacks.on_reject = [&](const order_reject& m) {
        logger.log("REJECT order_id=" + std::to_string(m.order_id) +
                   " reason=" + std::to_string(m.reject_reason));
    };
    client.callbacks.on_fill = [&](const order_fill& m) {
        logger.log("FILL order_id=" + std::to_string(m.order_id));
    };
    client.callbacks.on_closed = [&](const order_closed& m) {
        logger.log("CLOSED order_id=" + std::to_string(m.order_id));
    };
    client.callbacks.on_error = [&](const error_message& m) {
        logger.log("ERROR code=" + std::to_string(m.error_code));
    };

    // ── Connect & login ──────────────────────────────────────────────────────
    if (!client.connect()) {
        std::cerr << "Login failed\n";
        return 1;
    }

    std::atomic<bool> running{true};
    std::thread rx(responseThread, &client, &logger, &running);

    printHelp();

    std::string line;
    while (true) {
        std::cout << "> ";
        if (!std::getline(std::cin, line)) break;
        if (line.empty()) continue;

        logger.log("CMD " + line);

        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        try {
            if (cmd == "new") {
                uint32_t symbol, qty;
                int32_t price;
                std::string sideStr;

                iss >> symbol >> sideStr >> qty >> price;
                if (!iss) throw std::runtime_error("usage: new <symbol> <BUY|SELL> <qty> <price>");

                uint64_t oid = client.sendNewOrder(
                    symbol, parseSide(sideStr), qty, price
                );

                std::cout << "Submitted order_id=" << oid << "\n";
            }
            else if (cmd == "newx") {
                uint64_t order_id;
                uint32_t symbol;
                int side_raw;
                uint32_t qty;
                int32_t price;
                int flags = 0;

                iss >> order_id >> symbol >> side_raw >> qty >> price;
                if (!iss) {
                    throw std::runtime_error(
                        "usage: newx <order_id> <symbol> <side_raw> <qty> <price> [flags]"
                    );
                }
                iss >> flags;

                new_order msg = client.makeRawNewOrder(
                    order_id, symbol,
                    static_cast<SIDE>(side_raw),
                    qty, price,
                    static_cast<uint8_t>(flags)
                );

                client.sendRawNewOrder(msg);
                std::cout << "RAW new order sent (order_id=" << order_id << ")\n";
            }
            else if (cmd == "cancel") {
                uint64_t oid;
                iss >> oid;
                client.sendDeleteOrder(oid);
            }
            else if (cmd == "modify") {
                uint64_t oid;
                uint32_t qty;
                int32_t price;
                std::string sideStr;

                iss >> oid >> sideStr >> qty >> price;
                client.sendModifyOrder(oid, parseSide(sideStr), qty, price);
            }
            else if (cmd == "list") {
                for (const auto& [id, o] : client.orders()) {
                    std::cout << "order_id=" << id
                              << " qty_rem=" << o.remaining_qty
                              << " price=" << o.price << "\n";
                }
            }
            else if (cmd == "help") {
                printHelp();
            }
            else if (cmd == "quit") {
                break;
            }
            else {
                std::cout << "Unknown command\n";
            }
        }
        catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << "\n";
            logger.log(std::string("CMD_ERROR ") + e.what());
        }
    }

    running = false;
    rx.join();
    client.disconnect();
    logger.log("=== OE SHELL END ===");
    return 0;
}