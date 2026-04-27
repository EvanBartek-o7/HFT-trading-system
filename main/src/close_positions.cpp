#include "network.hpp"
#include "data_handler.hpp"
#include "oe_client.hpp"
#include "orderBook.hpp"
#include "dgram.hpp"
#include "types.hpp"

#include <iostream>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include <thread>
#include <chrono>

volatile sig_atomic_t running = 1;

void signalHandler(int) { running = 0; }

static std::pair<int32_t, int32_t> fetchServerPositions() {
    FILE* fp = popen("curl -s --max-time 5 http://129.74.160.245:5000/positions/7", "r");
    if (!fp) {
        std::cerr << "[POSITIONS API] popen failed\n";
        return {0, 0};
    }

    char buf[256];
    std::string resp;
    while (fgets(buf, sizeof(buf), fp)) resp += buf;
    pclose(fp);

    if (resp.empty()) {
        std::cerr << "[POSITIONS API] Empty response\n";
        return {0, 0};
    }

    auto parseField = [&](const std::string& key) -> int32_t {
        size_t pos = resp.find('"' + key + '"');
        if (pos == std::string::npos) return 0;
        pos = resp.find(':', pos);
        if (pos == std::string::npos) return 0;
        try { return static_cast<int32_t>(std::stoi(resp.substr(pos + 1))); }
        catch (...) { return 0; }
    };

    return {parseField("GOLD"), parseField("BLUE")};
}

static const OrderBook* getBook(const MarketDataHandler& handler, Symbol symbol_id) {
    const auto& books = handler.getBooks();
    auto it = books.find(symbol_id);
    if (it == books.end()) return nullptr;
    return &it->second;
}

int main(int argc, char* argv[]) {
    if (argc < 6) {
        std::cerr << "Usage: " << argv[0]
                  << " <live_addr> <live_port> <replay_addr> <replay_port> <local_ip>\n";
        std::cerr << "Example: " << argv[0]
                  << " 239.0.0.1 12345 239.0.0.2 12345 192.168.13.12\n";
        return 1;
    }

    signal(SIGINT,  signalHandler);
    signal(SIGTERM, signalHandler);

    NetworkManager netManager;
    if (!netManager.addMulticast(argv[1], argv[2], argv[5])) return 1;
    if (!netManager.addMulticast(argv[3], argv[4], argv[5])) return 1;
    if (!netManager.setupEpoll()) return 1;

    OrderEntryClient orderSender;
    if (!orderSender.connect()) {
        std::cerr << "Failed to connect to exchange\n";
        return 1;
    }

    // /dev/null suppresses CSV output we don't need here
    MarketDataHandler handler("/dev/null", "/dev/null");

    constexpr std::size_t BUF_SIZE = 65536;
    char live_buf[BUF_SIZE];
    std::size_t live_offset = 0;
    uint32_t last_replayed_seq = 0;

    // Wait up to 30 s for a snapshot so the order books are valid
    std::cout << "Waiting for book snapshot...\n";
    auto snapshot_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);

    while (!handler.isCaughtUp() && running) {
        if (std::chrono::steady_clock::now() > snapshot_deadline) {
            std::cerr << "Timed out waiting for book snapshot\n";
            orderSender.disconnect();
            return 1;
        }

        char temp[BUF_SIZE];
        int fd = -1;
        ssize_t bytes = netManager.poll(temp, BUF_SIZE, fd);
        if (bytes <= 0) {
            orderSender.poll();
            continue;
        }

        const md_header* hdr = reinterpret_cast<const md_header*>(temp);

        if (hdr->magic_number == MAGIC_NUMBER) {
            uint32_t pkt_len = static_cast<uint32_t>(bytes);
            if (live_offset + sizeof(pkt_len) + pkt_len <= sizeof(live_buf)) {
                std::memcpy(live_buf + live_offset, &pkt_len, sizeof(pkt_len));
                live_offset += sizeof(pkt_len);
                std::memcpy(live_buf + live_offset, temp, pkt_len);
                live_offset += pkt_len;
            }
        } else if (hdr->magic_number == SNAPSHOT_MAGIC_NUMBER) {
            handler.processSnapshot(temp, bytes);

            if (handler.isCaughtUp() && live_offset > 0) {
                std::size_t read_pos = 0;
                while (read_pos + sizeof(uint32_t) <= live_offset) {
                    uint32_t q_len = 0;
                    std::memcpy(&q_len, live_buf + read_pos, sizeof(q_len));
                    read_pos += sizeof(q_len);
                    if (read_pos + q_len > live_offset) break;
                    const md_header* q_hdr = reinterpret_cast<const md_header*>(live_buf + read_pos);
                    last_replayed_seq = std::max(last_replayed_seq, static_cast<uint32_t>(q_hdr->seq_num));
                    handler.processLive(live_buf + read_pos, q_len);
                    read_pos += q_len;
                }
                live_offset = 0;
            }
        }
    }

    if (!running) {
        orderSender.disconnect();
        return 0;
    }

    std::cout << "[POSITIONS API] Fetching server positions...\n";
    auto [gold, blue] = fetchServerPositions();
    std::cout << "[POSITIONS API] GOLD=" << gold << " BLUE=" << blue << "\n";

    if (gold == 0 && blue == 0) {
        std::cout << "No open positions. Exiting.\n";
        orderSender.disconnect();
        return 0;
    }

    // Drain any pending market-data packets for the freshest BBO
    auto refreshBooks = [&](int max_iters = 200) {
        for (int i = 0; i < max_iters; ++i) {
            char buf[BUF_SIZE];
            int fd = -1;
            ssize_t bytes = netManager.poll(buf, BUF_SIZE, fd);
            if (bytes <= 0) break;
            const md_header* hdr = reinterpret_cast<const md_header*>(buf);
            if (hdr->magic_number == MAGIC_NUMBER && handler.isCaughtUp())
                handler.processLive(buf, bytes);
        }
    };

    // Poll until all order IDs reach a terminal state or 10 s elapses
    auto waitForFills = [&](const std::vector<uint64_t>& oids) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(10000);
        while (std::chrono::steady_clock::now() < deadline) {
            orderSender.poll();
            bool all_done = std::all_of(oids.begin(), oids.end(), [&](uint64_t oid) {
                const TrackedOrder* o = orderSender.getOrder(oid);
                return !o || o->state == OrderState::FILLED
                          || o->state == OrderState::CANCELLED
                          || o->state == OrderState::REJECTED;
            });
            if (all_done) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    };

    auto flatten = [&](int32_t net, int symbol_id, const char* name) -> uint64_t {
        if (net == 0) return 0;
        SIDE side = (net > 0) ? SIDE::SELL : SIDE::BUY;
        uint32_t qty = static_cast<uint32_t>(net < 0 ? -net : net);
        const OrderBook* book = getBook(handler, Symbol(symbol_id));
        if (!book) {
            std::cerr << "[WARN] No book for " << name << ", cannot flatten\n";
            return 0;
        }
        auto [bid_qty, bid_price, ask_qty, ask_price] = book->getBestBidAsk();
        uint32_t price = (side == SIDE::SELL) ? bid_price.raw() : ask_price.raw();
        if (price == 0) {
            std::cerr << "[WARN] No valid price for " << name << ", cannot flatten\n";
            return 0;
        }
        std::cout << "[FLATTEN] " << name << " sending " << (side == SIDE::SELL ? "SELL" : "BUY")
                  << " qty=" << qty << " @ " << price << "\n";
        return orderSender.sendNewOrder(symbol_id, side, qty, static_cast<int32_t>(price), ORDER_FLAGS::NONE);
    };

    refreshBooks();
    uint64_t oid_gold = flatten(gold, 1, "GOLD");
    uint64_t oid_blue = flatten(blue, 2, "BLUE");

    std::vector<uint64_t> oids;
    if (oid_gold) oids.push_back(oid_gold);
    if (oid_blue) oids.push_back(oid_blue);
    waitForFills(oids);

    std::cout << "Disconnecting from exchange.\n";
    orderSender.disconnect();
    return 0;
}
