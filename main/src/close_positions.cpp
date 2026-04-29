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
#include <map>
#include <algorithm>
#include <thread>
#include <chrono>

volatile sig_atomic_t running = 1;

void signalHandler(int) { running = 0; }

struct SymbolInfo {
    uint32_t    id;
    std::string ticker;
};

static std::vector<SymbolInfo> fetchSymbols() {
    FILE* fp = popen("curl -s --max-time 5 http://129.74.160.245:5000/symbols", "r");
    if (!fp) { std::cerr << "[SYMBOLS API] popen failed\n"; return {}; }
    char buf[8192];
    std::string resp;
    while (fgets(buf, sizeof(buf), fp)) resp += buf;
    pclose(fp);
    if (resp.empty()) { std::cerr << "[SYMBOLS API] Empty response\n"; return {}; }

    std::vector<SymbolInfo> result;

    size_t pos = resp.find("\"symbols\"");
    if (pos == std::string::npos) return result;
    pos = resp.find('[', pos);
    if (pos == std::string::npos) return result;

    while ((pos = resp.find('{', pos)) != std::string::npos) {
        size_t end = resp.find('}', pos);
        if (end == std::string::npos) break;
        std::string obj = resp.substr(pos, end - pos + 1);

        size_t p = obj.find("\"id\"");
        if (p == std::string::npos) { pos = end + 1; continue; }
        p = obj.find(':', p) + 1;
        uint32_t id;
        try { id = static_cast<uint32_t>(std::stoi(obj.substr(p))); }
        catch (...) { pos = end + 1; continue; }

        p = obj.find("\"ticker\"");
        if (p == std::string::npos) { pos = end + 1; continue; }
        p = obj.find('"', obj.find(':', p) + 1) + 1;
        size_t q = obj.find('"', p);
        if (q == std::string::npos) { pos = end + 1; continue; }

        result.push_back({id, obj.substr(p, q - p)});
        pos = end + 1;
    }

    std::cout << "[SYMBOLS API] Loaded " << result.size() << " symbols\n";
    return result;
}

// Returns non-zero server positions keyed by symbol id.
static std::map<uint32_t, int32_t> fetchServerPositions(const std::vector<SymbolInfo>& syms) {
    FILE* fp = popen("curl -s --max-time 5 http://129.74.160.245:5000/positions/7", "r");
    std::map<uint32_t, int32_t> result;
    if (!fp) { std::cerr << "[POSITIONS API] popen failed\n"; return result; }
    char buf[512];
    std::string resp;
    while (fgets(buf, sizeof(buf), fp)) resp += buf;
    pclose(fp);
    if (resp.empty()) { std::cerr << "[POSITIONS API] Empty response\n"; return result; }

    auto parseField = [&](const std::string& key) -> int32_t {
        size_t p = resp.find('"' + key + '"');
        if (p == std::string::npos) return 0;
        p = resp.find(':', p);
        if (p == std::string::npos) return 0;
        try { return static_cast<int32_t>(std::stoi(resp.substr(p + 1))); }
        catch (...) { return 0; }
    };

    for (const auto& sym : syms) {
        int32_t val = parseField(sym.ticker);
        if (val != 0) result[sym.id] = val;
    }
    return result;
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
        return 1;
    }

    signal(SIGINT,  signalHandler);
    signal(SIGTERM, signalHandler);

    // Fetch symbol list first — needed to know which tickers to query positions for
    auto symbol_infos = fetchSymbols();
    if (symbol_infos.empty()) {
        std::cerr << "[WARN] Symbol API unavailable — falling back to symbols 1-12\n";
        for (uint32_t i = 1; i <= 13; ++i)
            symbol_infos.push_back({i, "SYM" + std::to_string(i)});
    }

    NetworkManager netManager;
    if (!netManager.addMulticast(argv[1], argv[2], argv[5])) return 1;
    if (!netManager.addMulticast(argv[3], argv[4], argv[5])) return 1;
    if (!netManager.setupEpoll()) return 1;

    OrderEntryClient orderSender;
    if (!orderSender.connect()) {
        std::cerr << "Failed to connect to exchange\n";
        return 1;
    }

    MarketDataHandler handler("/dev/null", "/dev/null");

    constexpr std::size_t BUF_SIZE = 65536;
    char live_buf[BUF_SIZE];
    std::size_t live_offset = 0;
    uint32_t last_replayed_seq = 0;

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
        if (bytes <= 0) { orderSender.poll(); continue; }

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

    if (!running) { orderSender.disconnect(); return 0; }

    // Fetch server positions for all known symbols
    std::cout << "[POSITIONS API] Fetching server positions...\n";
    auto positions = fetchServerPositions(symbol_infos);

    if (positions.empty()) {
        std::cout << "No open positions on server. Exiting.\n";
        orderSender.disconnect();
        return 0;
    }

    for (const auto& [sym_id, net] : positions) {
        // Find ticker for display
        std::string ticker = "SYM" + std::to_string(sym_id);
        for (const auto& si : symbol_infos)
            if (si.id == sym_id) { ticker = si.ticker; break; }
        std::cout << "[POSITIONS API] " << ticker << "=" << net << "\n";
    }

    // Drain pending market-data packets for the freshest BBO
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
    std::vector<uint64_t> oids;
    for (const auto& [sym_id, net] : positions) {
        std::string ticker = "SYM" + std::to_string(sym_id);
        for (const auto& si : symbol_infos)
            if (si.id == sym_id) { ticker = si.ticker; break; }
        uint64_t oid = flatten(net, static_cast<int>(sym_id), ticker.c_str());
        if (oid) oids.push_back(oid);
    }
    waitForFills(oids);

    std::cout << "Disconnecting from exchange.\n";
    orderSender.disconnect();
    return 0;
}
