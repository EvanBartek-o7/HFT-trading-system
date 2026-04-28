#include "main.hpp"

// Strategy Parameters
MMParams params {
    .base_qty        = 1,
    .max_qty         = 4,
    .depth_levels    = 5,
    .min_book_qty    = 5,

    .max_position    = 8,
    .skew_threshold  = 3,
    .skew_factor     = 1,    // was 2 — heavy skew pushes quotes outside the spread

    .slope_factor    = 0.02,
    .slope_threshold = 0.2,

    .min_edge        = 1,      // was 3 — must be inside the spread to capture it
    .max_edge        = 5,      // was 10 — 10 ticks is never competitive
    .stale_ticks     = 2,      // was 3 — re-quote quickly with tight min_edge

    .flatten_threshold = 6,
    .flatten_hold_secs = 3,    // was 5 — 5s is too long; 1s reacts before adverse selection mounts
    .flatten_qty       = 1,    // was 1 — peel off 3 units per aggressive order

    .slop_enabled    = false,
    .slop_min_ticks  = 1,
    .slop_max_ticks  = 2,
    .slop_min_qty    = 1,
    .slop_max_qty    = 2,
};

// Risk System
RiskLimits riskLimits {
    .max_order_qty        = 10,
    .max_qty_per_side     = 10,
    .max_exposure         = 10,
    .min_price            = 100,
    .max_price            = 10000,
    .max_price_bands      = 0.05,
    .max_position         = 8,
    .max_orders_per_second = 100,
    .max_orders_per_seq   = 5,
    .max_unacked_orders   = 50,  // was 20 — 12 symbols × 2 sides can hit 24+ pending; 20 blocked globally
    .shutdown_min_pnl     = -500,
    .shutdown_max_position = 10,
};

// Global flag for graceful shutdown
volatile sig_atomic_t running = 1;

// Debug flag - set to false to disable debug prints
const bool debug_enable = false;

void signalHandler(int) {
    running = 0;
}

// ── Tee buffer — writes every byte to both a stream and a file ────────────────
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

// Fetch symbol list from the exchange API. Returns id+ticker for each tradeable symbol.
std::vector<SymbolInfo> fetchSymbols() {
    FILE* fp = popen("curl -s --max-time 5 http://129.74.160.245:5000/symbols", "r");
    if (!fp) { std::cerr << "[SYMBOLS API] popen failed\n"; return {}; }
    char buf[8192];
    std::string resp;
    while (fgets(buf, sizeof(buf), fp)) resp += buf;
    pclose(fp);
    if (resp.empty()) { std::cerr << "[SYMBOLS API] Empty response\n"; return {}; }

    std::vector<SymbolInfo> result;

    // Walk each object in the "symbols" JSON array
    size_t pos = resp.find("\"symbols\"");
    if (pos == std::string::npos) return result;
    pos = resp.find('[', pos);
    if (pos == std::string::npos) return result;

    while ((pos = resp.find('{', pos)) != std::string::npos) {
        size_t end = resp.find('}', pos);
        if (end == std::string::npos) break;
        std::string obj = resp.substr(pos, end - pos + 1);

        // id
        size_t p = obj.find("\"id\"");
        if (p == std::string::npos) { pos = end + 1; continue; }
        p = obj.find(':', p) + 1;
        uint32_t id;
        try { id = static_cast<uint32_t>(std::stoi(obj.substr(p))); }
        catch (...) { pos = end + 1; continue; }

        // ticker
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

// Fetch server-side net positions for all known symbols (non-zero entries only).
std::map<uint32_t, int32_t> fetchServerPositions(const std::vector<SymbolInfo>& syms) {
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

const OrderBook* getBook(const MarketDataHandler& handler, Symbol symbol_id) {
    const auto& books = handler.getBooks();
    auto it = books.find(symbol_id);
    if (it == books.end()) return nullptr;
    return &it->second;
}

void displayOrderBook(const OrderBook& book, Symbol symbol) {
    std::cout << "\n" << std::string(50, '=') << "\n";
    std::cout << ">>> SYMBOL: " << symbol << " <<<\n";
    std::cout << "=== ORDER BOOK ===\n";
    std::cout << "      ASKS\n";
    std::cout << "  Price    | Qty    | Orders\n";
    std::cout << "  ---------+--------+-------\n";
    
    const auto& asks = book.getAsks();
    int ask_count = 0;
    for (auto it = asks.rbegin(); it != asks.rend() && ask_count < 10; ++it, ++ask_count) {
        const auto& [price, level] = *it;
        std::cout << "  " << std::setw(8) << price << " | "
                  << std::setw(6) << level.total_quantity << " | "
                  << std::setw(5) << level.order_count << "\n";
    }
    
    std::cout << "  ========= SPREAD =========\n";
    
    const auto& bids = book.getBids();
    int bid_count = 0;
    for (const auto& [price, level] : bids) {
        if (bid_count++ >= 20) break;
        std::cout << "  " << std::setw(8) << price << " | "
                  << std::setw(6) << level.total_quantity << " | "
                  << std::setw(5) << level.order_count << "\n";
    }
    
    std::cout << "  ---------+--------+-------\n";
    std::cout << "      BIDS\n";
    std::cout << "Total Orders: " << book.getTotalOrders() 
              << " | Price Levels: " << book.getPriceLevels() << "\n";
    std::cout << "===================\n";
}

int main(int argc, char* argv[]) {
    if (argc < 6) {
        std::cerr << "Usage: " << argv[0] 
                  << " <live_addr> <live_port> <replay_addr> <replay_port> <local_ip>\n";
        std::cerr << "Example: " << argv[0] 
                  << " 239.0.0.1 12345 239.0.0.2 12345 192.168.13.13\n";
        return 1;
    }

    // Set up signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // ── Log file setup ────────────────────────────────────────────────────────
    if (mkdir("../data", 0755) != 0 && errno != EEXIST) {
        std::cerr << "Failed to create data directory: " << strerror(errno) << std::endl;
        return 1;
    }

    // Build a timestamped log filename so runs don't overwrite each other
    {
        std::time_t now = std::time(nullptr);
        char ts[32];
        std::strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", std::localtime(&now));
        // store in a static so the ofstream lifetime covers main()
        static std::string log_path = std::string("../data/run_") + ts + ".txt";
        static std::ofstream log_file(log_path, std::ios::out | std::ios::trunc);
        if (!log_file.is_open()) {
            std::cerr << "Failed to open log file: " << log_path << "\n";
            return 1;
        }
        std::cout << "Logging output to " << log_path << "\n";

        // Tee both cout and cerr into the log file
        static TeeBuf cout_tee(std::cout.rdbuf(), log_file.rdbuf());
        static TeeBuf cerr_tee(std::cerr.rdbuf(), log_file.rdbuf());
        std::cout.rdbuf(&cout_tee);
        std::cerr.rdbuf(&cerr_tee);
    }
    // ─────────────────────────────────────────────────────────────────────────

    // Clear existing CSV files
    const std::string snapshots_path = "../data/snapshots.csv";
    const std::string trades_path    = "../data/trades.csv";
    
    if (access(snapshots_path.c_str(), F_OK) == 0) {
        if (unlink(snapshots_path.c_str()) != 0) {
            std::cerr << "Failed to remove " << snapshots_path << ": " << strerror(errno) << std::endl;
        } else {
            if (debug_enable) std::cout << "Cleared existing " << snapshots_path << std::endl;
        }
    }
    
    if (access(trades_path.c_str(), F_OK) == 0) {
        if (unlink(trades_path.c_str()) != 0) {
            std::cerr << "Failed to remove " << trades_path << ": " << strerror(errno) << std::endl;
        } else {
            if (debug_enable) std::cout << "Cleared existing " << trades_path << std::endl;
        }
    }
    
    try {
        /* NETWORK AND PACKET PROCESSING */

        NetworkManager netManager;
        
        if (!netManager.addMulticast(argv[1], argv[2], argv[5])) {  // live
            return 1;
        }
        if (!netManager.addMulticast(argv[3], argv[4], argv[5])) {  // snapshot
            return 1;
        }
        
        if (!netManager.setupEpoll()) {
            return 1;
        }
        
        std::cout << "\nListening for market data...\n";
        std::cout << "Press Ctrl+C to stop\n\n";
        
        const std::size_t BUFFER_SIZE = 65536;

        char live_packets_buffer[BUFFER_SIZE];
        std::size_t live_buffer_offset = 0;
        uint32_t last_replayed_seq = 0;
        uint32_t last_live_seq     = 0;

        MarketDataHandler handler(snapshots_path, trades_path);

        OrderEntryClient orderSender;

        struct SymbolContext {
            std::string              ticker;
            std::unique_ptr<PositionTracker> position;
            std::unique_ptr<PNLTracker>      pnl;
            std::unique_ptr<ExposureTracker> exposure;
            std::unique_ptr<Strategy>        strategy;
            std::unique_ptr<RiskSystem>      risk;
        };

        // Fetch live symbol list; fall back to hardcoded 1-12 if the API is unreachable
        auto symbol_infos = fetchSymbols();
        if (symbol_infos.empty()) {
            std::cerr << "[WARN] Symbol API unavailable — falling back to symbols 1-12\n";
            for (uint32_t i = 1; i <= 12; ++i)
                symbol_infos.push_back({i, "SYM" + std::to_string(i)});
        }
        // Do not market-make the ETF (symbol 13)
        symbol_infos.erase(
            std::remove_if(symbol_infos.begin(), symbol_infos.end(),
                           [](const SymbolInfo& s) { return s.id == 13; }),
            symbol_infos.end());

        std::map<uint32_t, SymbolContext> symbols;
        for (const auto& si : symbol_infos) {
            uint32_t sym = si.id;
            SymbolContext ctx;
            ctx.ticker   = si.ticker;
            ctx.position = std::make_unique<PositionTracker>();
            ctx.pnl      = std::make_unique<PNLTracker>(*ctx.position);
            ctx.exposure = std::make_unique<ExposureTracker>(orderSender, *ctx.position, sym);
            ctx.strategy = std::make_unique<Strategy>(*ctx.position, orderSender, params, *ctx.exposure);
            ctx.risk     = std::make_unique<RiskSystem>(*ctx.strategy, orderSender, *ctx.position, *ctx.exposure, riskLimits, *ctx.pnl);
            ctx.risk->wire_callbacks(sym);
            RiskSystem* risk_ptr = ctx.risk.get();
            ctx.strategy->setOrderGate([risk_ptr](SIDE side, uint32_t qty, int32_t price) {
                return risk_ptr->check_order(side, qty, price);
            });
            ctx.strategy->setQtyCap([risk_ptr](SIDE side) {
                return risk_ptr->qty_headroom(side);
            });
            symbols.emplace(sym, std::move(ctx));
        }

        orderSender.setRateLimit(50);   // conservative start; tune after observing [OE] logs

        int orderTester = 0;
        if (!orderSender.connect()) {
            throw std::runtime_error("Failed to connect order sender to exchange.");
        }
        
        while (running) {
            orderSender.poll();

            int fd = -1;
            char temp_buffer[BUFFER_SIZE];
            memset(temp_buffer, 0, sizeof(temp_buffer));

            ssize_t bytes = netManager.poll(temp_buffer, BUFFER_SIZE, fd);

            if (bytes > 0) {
                const md_header* hdr = reinterpret_cast<const md_header*>(temp_buffer);

                if (hdr->magic_number == MAGIC_NUMBER) {
                    if (!handler.isCaughtUp()) {
                        const uint32_t pkt_len = static_cast<uint32_t>(bytes);

                        if (live_buffer_offset + sizeof(pkt_len) + pkt_len <= sizeof(live_packets_buffer)) {
                            std::memcpy(live_packets_buffer + live_buffer_offset, &pkt_len, sizeof(pkt_len));
                            live_buffer_offset += sizeof(pkt_len);
                            std::memcpy(live_packets_buffer + live_buffer_offset, temp_buffer, pkt_len);
                            live_buffer_offset += pkt_len;

                            if (debug_enable)
                                std::cout << "[DEBUG] Queued live packet seq=" << hdr->seq_num
                                        << " (" << pkt_len << " bytes)\n";
                        } else {
                            std::cerr << "[WARN] live_packets_buffer full, dropping seq="
                                    << hdr->seq_num << "\n";
                        }
                    }
                    else {
                        if (hdr->seq_num.raw() <= last_replayed_seq) {
                            if (debug_enable)
                                std::cout << "[DEBUG] Skipping duplicate live seq=" 
                                        << hdr->seq_num << " (already replayed)\n";
                        } 
                        else {
                            handler.processLive(temp_buffer, bytes);
                        }
                    }
                }
                else if (hdr->magic_number == SNAPSHOT_MAGIC_NUMBER) {
                    if (!handler.isCaughtUp()) {
                        std::cout << "Snapshot Packet" << std::endl;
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
                                last_replayed_seq = std::max(last_replayed_seq, static_cast<uint32_t>(q_hdr->seq_num));
                                last_live_seq = last_replayed_seq;

                                handler.processLive(live_packets_buffer + read_pos, q_len);
                                read_pos += q_len;
                            }
                            live_buffer_offset = 0;
                        }
                    } 
                }

                uint32_t cur_seq = static_cast<uint32_t>(hdr->seq_num);

                if (debug_enable) std::cout << "Current sequence number: " << cur_seq << std::endl;

                if (hdr->magic_number == MAGIC_NUMBER && handler.isCaughtUp()) {
                    cur_seq = static_cast<uint32_t>(hdr->seq_num);

                    if (last_live_seq != 0 && cur_seq != last_live_seq + 1) {
                        std::cerr << "[WARN] Sequence gap detected: expected seq="
                                << (last_live_seq + 1)
                                << " but got seq=" << cur_seq
                                << " (missed " << (cur_seq - last_live_seq - 1) << " packets)\n";
                    }

                    last_live_seq = cur_seq;
                }

                if (!handler.isCaughtUp()) continue;

                // ── Seq update + per-symbol market making ─────────────────────
                for (auto& [sym, ctx] : symbols) {
                    ctx.risk->on_seq_update();

                    const OrderBook* book = getBook(handler, Symbol(sym));
                    if (!book) continue;
                    auto [bid_qty, bid_price, ask_qty, ask_price] = book->getBestBidAsk();
                    if (bid_price.raw() == 0 || ask_price.raw() == 0) continue;

                    ctx.risk->update_market(bid_price.raw(), ask_price.raw());
                    auto [bid_depth, ask_depth] = ctx.strategy->sampleDepth(*book);
                    double   slope = ctx.strategy->calcSlope(bid_depth, ask_depth);
                    uint32_t qty   = ctx.strategy->calcQty(bid_depth + ask_depth);
                    ctx.strategy->on_market_update(sym, *book, slope, bid_depth, ask_depth, qty);
                }

                // ── Status print ──────────────────────────────────────────────
                for (const auto& [sym, ctx] : symbols) {
                    std::cout << "[" << ctx.ticker << "]"
                              << " pos="      << static_cast<int32_t>(ctx.position->getPosition().raw())
                              << " net_exp="  << ctx.exposure->get_net_exposure()
                              << " buy_exp="  << ctx.exposure->get_buy_exposure()
                              << " sell_exp=" << ctx.exposure->get_sell_exposure()
                              << " buy_qty="  << ctx.exposure->get_outstanding_buy_qty()
                              << " sell_qty=" << ctx.exposure->get_outstanding_sell_qty()
                              << " rpnl="     << ctx.pnl->get_realized_pnl()
                              << " upnl="     << ctx.pnl->get_unrealized_pnl()
                              << " total="    << ctx.pnl->get_total_pnl()
                              << "\n";
                }
            } 
        }

        std::cout << "\n=== FINAL ORDER BOOKS ===\n";
        for (const auto& [sym, book] : handler.getBooks()) {
            displayOrderBook(book, sym);
        }

        std::cout << std::endl << "Shutting down — cancelling all open orders...\n";
        for (auto& [sym, ctx] : symbols) ctx.risk->cancel_all_orders();

        // Prevent PNL-triggered emergency shutdown from disconnecting while
        // closing orders are still in flight.
        for (auto& [sym, ctx] : symbols) ctx.risk->enter_closing_mode();

        // Poll pending market-data packets to refresh the order books with the
        // latest BBO before sending any flatten orders.
        auto refreshBooks = [&](int max_iters = 200) {
            for (int i = 0; i < max_iters; ++i) {
                char buf[65536];
                int fd = -1;
                ssize_t bytes = netManager.poll(buf, sizeof(buf), fd);
                if (bytes <= 0) break;
                const md_header* hdr = reinterpret_cast<const md_header*>(buf);
                if (hdr->magic_number == MAGIC_NUMBER && handler.isCaughtUp())
                    handler.processLive(buf, bytes);
            }
        };

        // Poll until all supplied order IDs reach a terminal state or 10s elapses.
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

        // Flatten this session's net position.
        auto flattenPosition = [&](PositionTracker& pos, int symbol_id, const char* name) -> uint64_t {
            int32_t net = static_cast<int32_t>(pos.getPosition().raw());
            if (net == 0) return 0;

            SIDE side = (net > 0) ? SIDE::SELL : SIDE::BUY;
            uint32_t qty = static_cast<uint32_t>(std::abs(net));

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
        {
            std::vector<uint64_t> oids;
            for (auto& [sym, ctx] : symbols) {
                uint64_t oid = flattenPosition(*ctx.position, static_cast<int>(sym), ctx.ticker.c_str());
                if (oid) oids.push_back(oid);
            }
            waitForFills(oids);
        }

        // Extra wait so the exchange reflects this session's fills before we query.
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        std::cout << "\n[POSITIONS API] Querying server for residual positions from other sessions...\n";
        auto server_positions = fetchServerPositions(symbol_infos);
        for (const auto& [sym, net] : server_positions) {
            auto it = symbols.find(sym);
            const char* ticker = (it != symbols.end()) ? it->second.ticker.c_str() : "UNKNOWN";
            std::cout << "[POSITIONS API] " << ticker << "=" << net << "\n";
        }

        if (!server_positions.empty()) {
            auto flattenServer = [&](int32_t net, int symbol_id, const char* name) -> uint64_t {
                if (net == 0) return 0;
                SIDE side = (net > 0) ? SIDE::SELL : SIDE::BUY;
                uint32_t qty = static_cast<uint32_t>(std::abs(net));
                const OrderBook* book = getBook(handler, Symbol(symbol_id));
                if (!book) {
                    std::cerr << "[WARN] No book for " << name << ", cannot flatten server position\n";
                    return 0;
                }
                auto [bid_qty, bid_price, ask_qty, ask_price] = book->getBestBidAsk();
                uint32_t price = (side == SIDE::SELL) ? bid_price.raw() : ask_price.raw();
                if (price == 0) {
                    std::cerr << "[WARN] No valid price for " << name << ", cannot flatten server position\n";
                    return 0;
                }
                std::cout << "[FLATTEN SERVER] " << name << " sending "
                          << (side == SIDE::SELL ? "SELL" : "BUY")
                          << " qty=" << qty << " @ " << price << "\n";
                return orderSender.sendNewOrder(symbol_id, side, qty, static_cast<int32_t>(price), ORDER_FLAGS::NONE);
            };

            refreshBooks();
            std::vector<uint64_t> soids;
            for (const auto& [sym, net] : server_positions) {
                auto it = symbols.find(sym);
                const char* ticker = (it != symbols.end()) ? it->second.ticker.c_str() : "UNKNOWN";
                uint64_t soid = flattenServer(net, static_cast<int>(sym), ticker);
                if (soid) soids.push_back(soid);
            }
            waitForFills(soids);
        }

        std::cout << "Disconnecting from exchange...\n";
        orderSender.disconnect();
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}