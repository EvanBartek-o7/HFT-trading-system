#include "main_arb.hpp"

// ── Arb Parameters ────────────────────────────────────────────────────────────
StatArbParams arbParams {
    .basket_qty        = 1,
    .min_spread_ticks  = 1.0,   // minimum profit in underlying ticks (tick=5) before firing
    .max_open_baskets  = 1,     // one cycle at a time — increase once stable
    .stale_ticks       = 5,     // ticks of drift before refreshing a resting exit order

    .etf_service_url   = "http://129.74.160.245:5000",
    .team_name         = "group7",
    .password          = "T2JqqnQy",
};

// ── Arb Risk Limits ───────────────────────────────────────────────────────────
ArbRiskLimits arbRiskLimits {
    .max_order_qty        = 5,
    .min_price            = 100,
    .max_price            = 100000,   // basket sum can be large (10 stocks * ~price each)
    .max_price_bands      = 0.05,
    .max_open_cycles      = 1,
    .max_capital_at_risk  = 100000,   // tune after observing typical basket prices
    .max_orders_per_second = 200,
    .max_unhedged_position = 10,
    .shutdown_min_pnl     = -5000,
};

// ── Global state ──────────────────────────────────────────────────────────────
volatile sig_atomic_t running = 1;
const bool debug_enable = false;

void signalHandler(int) { running = 0; }

// ── TeeBuf — identical to main.cpp ───────────────────────────────────────────
class TeeBuf : public std::streambuf {
public:
    TeeBuf(std::streambuf* primary, std::streambuf* secondary)
        : primary_(primary), secondary_(secondary) {}
protected:
    int overflow(int c) override {
        if (c == EOF) return !EOF;
        if (primary_->sputc(c) == EOF)   return EOF;
        if (secondary_->sputc(c) == EOF) return EOF;
        return c;
    }
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        std::streamsize w1 = primary_->sputn(s, n);
        std::streamsize w2 = secondary_->sputn(s, n);
        return std::min(w1, w2);
    }
private:
    std::streambuf* primary_;
    std::streambuf* secondary_;
};

// ── Helpers — copied from main.cpp ───────────────────────────────────────────

const OrderBook* getBook(const MarketDataHandler& handler, Symbol symbol_id) {
    const auto& books = handler.getBooks();
    auto it = books.find(symbol_id);
    if (it == books.end()) return nullptr;
    return &it->second;
}

// Fetch server positions via ETF service REST API.
// Returns ticker -> net position for non-zero entries.
std::map<uint32_t, int32_t> fetchServerPositions() {
    FILE* fp = popen("curl -s --max-time 5 http://129.74.160.245:5000/positions/7", "r");
    std::map<uint32_t, int32_t> result;
    if (!fp) { std::cerr << "[POSITIONS API] popen failed\n"; return result; }
    char buf[512];
    std::string resp;
    while (fgets(buf, sizeof(buf), fp)) resp += buf;
    pclose(fp);
    if (resp.empty()) { std::cerr << "[POSITIONS API] Empty response\n"; return result; }

    // Map ticker -> symbol ID for the symbols we care about
    static const std::map<std::string, uint32_t> ticker_to_id = {
        {"KNAN",3},{"STED",4},{"FISH",5},{"DILN",6},{"SORN",7},
        {"RYAN",8},{"LYON",9},{"WLSH",10},{"LEWI",11},{"BDIN",12},{"UNDY",13}
    };

    auto parseField = [&](const std::string& key) -> int32_t {
        size_t p = resp.find('"' + key + '"');
        if (p == std::string::npos) return 0;
        p = resp.find(':', p);
        if (p == std::string::npos) return 0;
        try { return static_cast<int32_t>(std::stoi(resp.substr(p + 1))); }
        catch (...) { return 0; }
    };

    for (const auto& [ticker, id] : ticker_to_id) {
        int32_t val = parseField(ticker);
        if (val != 0) result[id] = val;
    }
    return result;
}

// ── main ──────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    if (argc < 6) {
        std::cerr << "Usage: " << argv[0]
                  << " <live_addr> <live_port> <replay_addr> <replay_port> <local_ip>\n";
        std::cerr << "Example: " << argv[0]
                  << " 239.0.0.1 12345 239.0.0.2 12345 192.168.13.13\n";
        return 1;
    }

    signal(SIGINT,  signalHandler);
    signal(SIGTERM, signalHandler);

    // ── Log file ──────────────────────────────────────────────────────────────
    if (mkdir("../data", 0755) != 0 && errno != EEXIST) {
        std::cerr << "Failed to create data directory: " << strerror(errno) << "\n";
        return 1;
    }
    {
        std::time_t now = std::time(nullptr);
        char ts[32];
        std::strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", std::localtime(&now));
        static std::string   log_path = std::string("../data/arb_run_") + ts + ".txt";
        static std::ofstream log_file(log_path, std::ios::out | std::ios::trunc);
        if (!log_file.is_open()) {
            std::cerr << "Failed to open log file: " << log_path << "\n";
            return 1;
        }
        std::cout << "Logging output to " << log_path << "\n";
        static TeeBuf cout_tee(std::cout.rdbuf(), log_file.rdbuf());
        static TeeBuf cerr_tee(std::cerr.rdbuf(), log_file.rdbuf());
        std::cout.rdbuf(&cout_tee);
        std::cerr.rdbuf(&cerr_tee);
    }

    // ── CSV paths ─────────────────────────────────────────────────────────────
    const std::string snapshots_path = "../data/arb_snapshots.csv";
    const std::string trades_path    = "../data/arb_trades.csv";
    for (const auto& path : {snapshots_path, trades_path}) {
        if (access(path.c_str(), F_OK) == 0 && unlink(path.c_str()) != 0)
            std::cerr << "Failed to remove " << path << ": " << strerror(errno) << "\n";
    }

    try {
        // ── Network ───────────────────────────────────────────────────────────
        NetworkManager netManager;
        if (!netManager.addMulticast(argv[1], argv[2], argv[5])) return 1;  // live
        if (!netManager.addMulticast(argv[3], argv[4], argv[5])) return 1;  // snapshot
        if (!netManager.setupEpoll()) return 1;

        std::cout << "\n[ARB] Listening for market data...\n";
        std::cout << "Press Ctrl+C to stop\n\n";

        const std::size_t BUFFER_SIZE = 65536;
        char     live_packets_buffer[BUFFER_SIZE];
        std::size_t live_buffer_offset = 0;
        uint32_t    last_replayed_seq  = 0;
        uint32_t    last_live_seq      = 0;

        MarketDataHandler handler(snapshots_path, trades_path);
        OrderEntryClient  oe;

        // ── Strategy + risk construction ──────────────────────────────────────
        // Single shared PositionTracker and PNLTracker covering all 11 symbols.
        // The arb is always hedged so aggregate position is the right thing to track.
        PositionTracker pos;
        PNLTracker      pnl(pos);
        ExposureTracker exposure(oe, pos, ETF_SYMBOL_ID);  // ETF as anchor symbol

        StrategyArb     strategy(oe, arbParams, exposure, pos);
        RiskSystemArb   risk(strategy, oe, arbRiskLimits, pnl);

        // Wire OE callbacks — must happen before oe.connect()
        risk.wire_callbacks(UNDERLYING_IDS, ETF_SYMBOL_ID);
        strategy.setOrderGate([&risk](SIDE side, uint32_t qty, int32_t price) {
            return risk.check_order(side, qty, price);
        });

        oe.setRateLimit(200);
        if (!oe.connect())
            throw std::runtime_error("Failed to connect to exchange.");

        // ── Main loop ─────────────────────────────────────────────────────────
        while (running) {
            oe.poll();

            if (risk.is_shutdown()) {
                std::cerr << "[ARB] Risk shutdown triggered — exiting loop\n";
                running = 0;
                break;
            }

            int  fd = -1;
            char temp_buffer[BUFFER_SIZE];
            memset(temp_buffer, 0, sizeof(temp_buffer));

            ssize_t bytes = netManager.poll(temp_buffer, BUFFER_SIZE, fd);
            if (bytes <= 0) continue;

            const md_header* hdr = reinterpret_cast<const md_header*>(temp_buffer);

            // ── Snapshot / live packet handling (identical to main.cpp) ───────
            if (hdr->magic_number == MAGIC_NUMBER) {
                if (!handler.isCaughtUp()) {
                    const uint32_t pkt_len = static_cast<uint32_t>(bytes);
                    if (live_buffer_offset + sizeof(pkt_len) + pkt_len <= sizeof(live_packets_buffer)) {
                        std::memcpy(live_packets_buffer + live_buffer_offset, &pkt_len, sizeof(pkt_len));
                        live_buffer_offset += sizeof(pkt_len);
                        std::memcpy(live_packets_buffer + live_buffer_offset, temp_buffer, pkt_len);
                        live_buffer_offset += pkt_len;
                    } else {
                        std::cerr << "[WARN] live_packets_buffer full, dropping seq=" << hdr->seq_num << "\n";
                    }
                } else {
                    if (hdr->seq_num.raw() <= last_replayed_seq) {
                        if (debug_enable)
                            std::cout << "[DEBUG] Skipping duplicate live seq=" << hdr->seq_num << "\n";
                    } else {
                        handler.processLive(temp_buffer, bytes);
                    }
                }
            } else if (hdr->magic_number == SNAPSHOT_MAGIC_NUMBER) {
                if (!handler.isCaughtUp()) {
                    std::cout << "Snapshot Packet\n";
                    handler.processSnapshot(temp_buffer, bytes);

                    if (handler.isCaughtUp() && live_buffer_offset > 0) {
                        std::size_t read_pos = 0;
                        while (read_pos + sizeof(uint32_t) <= live_buffer_offset) {
                            uint32_t q_len = 0;
                            std::memcpy(&q_len, live_packets_buffer + read_pos, sizeof(q_len));
                            read_pos += sizeof(q_len);
                            if (read_pos + q_len > live_buffer_offset) {
                                std::cerr << "[WARN] Corrupt queued packet, discarding queue\n";
                                break;
                            }
                            const md_header* q_hdr = reinterpret_cast<const md_header*>(
                                live_packets_buffer + read_pos);
                            last_replayed_seq = std::max(last_replayed_seq,
                                                         static_cast<uint32_t>(q_hdr->seq_num));
                            last_live_seq = last_replayed_seq;
                            handler.processLive(live_packets_buffer + read_pos, q_len);
                            read_pos += q_len;
                        }
                        live_buffer_offset = 0;
                    }
                }
            }

            // Sequence gap detection
            uint32_t cur_seq = static_cast<uint32_t>(hdr->seq_num);
            if (hdr->magic_number == MAGIC_NUMBER && handler.isCaughtUp()) {
                if (last_live_seq != 0 && cur_seq != last_live_seq + 1)
                    std::cerr << "[WARN] Seq gap: expected " << (last_live_seq + 1)
                              << " got " << cur_seq
                              << " (missed " << (cur_seq - last_live_seq - 1) << ")\n";
                last_live_seq = cur_seq;
            }

            if (!handler.isCaughtUp()) continue;

            // ── Dispatch market data to strategy ──────────────────────────────
            // Route each symbol's book update to the appropriate strategy handler.
            // Update risk BBO cache for fat-finger checks at the same time.
            for (uint32_t sym_id : ALL_SYMBOLS) {
                const OrderBook* book = getBook(handler, Symbol(sym_id));
                if (!book) continue;

                auto [bid_qty, bid_price, ask_qty, ask_price] = book->getBestBidAsk();
                if (bid_price.raw() == 0 || ask_price.raw() == 0) continue;

                risk.update_market(sym_id, bid_price.raw(), ask_price.raw());

                if (sym_id == ETF_SYMBOL_ID) {
                    strategy.on_etf_update(*book);
                } else {
                    strategy.on_underlying_update(sym_id, *book);
                }
            }

            // ── Status print ──────────────────────────────────────────────────────────────
        auto cspr = strategy.creation_spread();
        auto rspr = strategy.redemption_spread();

        // Raw diagnostic numbers
        const OrderBook* etf_book = getBook(handler, Symbol(ETF_SYMBOL_ID));
        int32_t etf_bid = 0, etf_ask = 0;
        if (etf_book) {
            auto [bq, bp, aq, ap] = etf_book->getBestBidAsk();
            etf_bid = bp.raw();
            etf_ask = ap.raw();
            pnl.update_mark_price((etf_bid + etf_ask) / 2);
        }

        int64_t basket_bid_sum = 0, basket_ask_sum = 0;
        for (uint32_t sym_id : UNDERLYING_IDS) {
            const OrderBook* book = getBook(handler, Symbol(sym_id));
            if (!book) continue;
            auto [bq, bp, aq, ap] = book->getBestBidAsk();
            basket_bid_sum += bp.raw();
            basket_ask_sum += ap.raw();
        }

        std::cout << "[ARB]"
                << " open_cycles="       << strategy.get_open_basket_count()
                << " creation_spread="   << (cspr ? std::to_string(*cspr) : "n/a")
                << " redemption_spread=" << (rspr ? std::to_string(*rspr) : "n/a")
                << " capital_at_risk="   << risk.committed_capital()
                << " position="          << pos.getPosition().raw()
                << " net_exposure="      << exposure.get_net_exposure()
                << " unrealised_pnl="    << pnl.get_unrealized_pnl()
                << " realised_pnl="      << risk.realised_pnl()
                << "\n";
        std::cout << "[ARB DIAG]"
                << " etf_bid="        << etf_bid
                << " etf_ask="        << etf_ask
                << " basket_bid_sum=" << basket_bid_sum
                << " basket_ask_sum=" << basket_ask_sum
                << " etf_vs_basket_bid=" << (etf_bid - basket_ask_sum)
                << " etf_vs_basket_ask=" << (basket_bid_sum - etf_ask)
                << "\n";
                }

        // ── Shutdown sequence ─────────────────────────────────────────────────
        std::cout << "\n[ARB] Shutting down — cancelling all open orders...\n";
        risk.cancel_all_orders();
        risk.enter_closing_mode();

        // Refresh books before flattening
        auto refreshBooks = [&](int max_iters = 200) {
            for (int i = 0; i < max_iters; ++i) {
                char buf[65536];
                int  fd_   = -1;
                ssize_t b  = netManager.poll(buf, sizeof(buf), fd_);
                if (b <= 0) break;
                const md_header* h = reinterpret_cast<const md_header*>(buf);
                if (h->magic_number == MAGIC_NUMBER && handler.isCaughtUp())
                    handler.processLive(buf, b);
            }
        };

        auto waitForFills = [&](const std::vector<uint64_t>& oids) {
            auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(10000);
            while (std::chrono::steady_clock::now() < deadline) {
                oe.poll();
                bool all_done = std::all_of(oids.begin(), oids.end(), [&](uint64_t oid) {
                    const TrackedOrder* o = oe.getOrder(oid);
                    return !o || o->state == OrderState::FILLED
                              || o->state == OrderState::CANCELLED
                              || o->state == OrderState::REJECTED;
                });
                if (all_done) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        };

        // Flatten any residual position on the matching engine.
        // Under normal operation this should be zero — every entry fill is
        // paired with a /create or /redeem and then an exit order.
        // It can be non-zero if a cycle was aborted mid-flight.
        auto flattenSymbol = [&](uint32_t sym_id, const char* name) -> uint64_t {
            const OrderBook* book = getBook(handler, Symbol(sym_id));
            if (!book) {
                std::cerr << "[FLATTEN] No book for " << name << "\n";
                return 0;
            }
            // Use aggregate position — arb doesn't track per-symbol separately
            int32_t net = pos.getPosition().raw();
            if (net == 0) return 0;

            SIDE     side  = (net > 0) ? SIDE::SELL : SIDE::BUY;
            uint32_t qty   = static_cast<uint32_t>(std::abs(net));
            auto [bq, bp, aq, ap] = book->getBestBidAsk();
            int32_t  price = (side == SIDE::SELL) ? bp.raw() : ap.raw();
            if (price == 0) {
                std::cerr << "[FLATTEN] No valid price for " << name << "\n";
                return 0;
            }
            std::cout << "[FLATTEN] " << name
                      << (side == SIDE::SELL ? " SELL" : " BUY")
                      << " qty=" << qty << " @ " << price << "\n";
            return oe.sendNewOrder(sym_id, side, qty, price, ORDER_FLAGS::NONE);
        };

        refreshBooks();
        {
            std::vector<uint64_t> oids;
            // Attempt to flatten each symbol individually in case of partial legs
            for (uint32_t sym_id : ALL_SYMBOLS) {
                static const std::map<uint32_t, const char*> names = {
                    {3,"KNAN"},{4,"STED"},{5,"FISH"},{6,"DILN"},{7,"SORN"},
                    {8,"RYAN"},{9,"LYON"},{10,"WLSH"},{11,"LEWI"},{12,"BDIN"},{13,"UNDY"}
                };
                auto it = names.find(sym_id);
                uint64_t oid = flattenSymbol(sym_id, it != names.end() ? it->second : "?");
                if (oid) oids.push_back(oid);
            }
            waitForFills(oids);
        }

        // Query server-side residual positions (catches positions from prior sessions
        // or ETF service adjustments that didn't come through matching engine fills)
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        std::cout << "\n[POSITIONS API] Querying server for residual positions...\n";
        auto server_positions = fetchServerPositions();
        for (const auto& [sym, net] : server_positions)
            std::cout << "[POSITIONS API] sym=" << sym << " net=" << net << "\n";

        if (!server_positions.empty()) {
            refreshBooks();
            std::vector<uint64_t> soids;
            static const std::map<uint32_t, const char*> names = {
                {3,"KNAN"},{4,"STED"},{5,"FISH"},{6,"DILN"},{7,"SORN"},
                {8,"RYAN"},{9,"LYON"},{10,"WLSH"},{11,"LEWI"},{12,"BDIN"},{13,"UNDY"}
            };
            for (const auto& [sym_id, net] : server_positions) {
                if (net == 0) continue;
                const OrderBook* book = getBook(handler, Symbol(sym_id));
                if (!book) continue;
                SIDE     side  = (net > 0) ? SIDE::SELL : SIDE::BUY;
                uint32_t qty   = static_cast<uint32_t>(std::abs(net));
                auto [bq, bp, aq, ap] = book->getBestBidAsk();
                int32_t  price = (side == SIDE::SELL) ? bp.raw() : ap.raw();
                if (price == 0) continue;
                auto it = names.find(sym_id);
                const char* name = (it != names.end()) ? it->second : "?";
                std::cout << "[FLATTEN SERVER] " << name
                          << (side == SIDE::SELL ? " SELL" : " BUY")
                          << " qty=" << qty << " @ " << price << "\n";
                uint64_t oid = oe.sendNewOrder(sym_id, side, qty, price, ORDER_FLAGS::NONE);
                if (oid) soids.push_back(oid);
            }
            waitForFills(soids);
        }

        std::cout << "[ARB] Disconnecting from exchange...\n";
        oe.disconnect();

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}