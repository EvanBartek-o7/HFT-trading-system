#include "main.hpp"

// Strategy Parameters
MMParams params {
    .base_qty        = 1,
    .max_qty         = 10,
    .depth_levels    = 5,
    .min_book_qty    = 5,

    .max_position    = 10,
    .skew_threshold  = 3,
    .skew_factor     = 1.5,

    .slope_factor    = 0.02,
    .slope_threshold = 0.2,

    .min_edge        = 2,
    .max_edge        = 10,
    .stale_ticks     = 5,

    .slop_enabled    = false,
    .slop_min_ticks  = 1,
    .slop_max_ticks  = 3,
    .slop_min_qty    = 1,
    .slop_max_qty    = 5,
};

// Risk System
RiskLimits riskLimits {
    .max_order_qty        = 10,
    .max_qty_per_side     = 10,
    .max_exposure         = 10,
    .min_price            = 100,
    .max_price            = 10000,
    .max_price_bands      = 0.05,
    .max_position         = 10,
    .max_orders_per_second = 10,
    .max_orders_per_seq   = 5,
    .max_unacked_orders   = 20,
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

        /* RISK CHECK (CHANGE TO HAVE ONE PER SYMBOL) */

        OrderEntryClient orderSender;

        PositionTracker positionGold;
        PNLTracker pnlGold(positionGold);
        ExposureTracker exposureGold(orderSender, positionGold, 1);

        PositionTracker positionBlue;
        PNLTracker pnlBlue(positionBlue);
        ExposureTracker exposureBlue(orderSender, positionBlue, 2);

        Strategy marketMakerGold(positionGold, orderSender, params, exposureGold);
        Strategy marketMakerBlue(positionBlue, orderSender, params, exposureBlue);

        RiskSystem riskCheckerGold(marketMakerGold, orderSender, positionGold, exposureGold, riskLimits, pnlGold);
        RiskSystem riskCheckerBlue(marketMakerBlue, orderSender, positionBlue, exposureBlue, riskLimits, pnlBlue);

        riskCheckerGold.wire_callbacks(1);
        riskCheckerBlue.wire_callbacks(2);   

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

                // ── Seq update ────────────────────────────────────────────────
                riskCheckerGold.on_seq_update();
                riskCheckerBlue.on_seq_update();

                // ── Gold ──────────────────────────────────────────────────────
                const OrderBook* bookGold = getBook(handler, Symbol(1));
                if (bookGold) {
                    auto [bid_qty, bid_price, ask_qty, ask_price] = bookGold->getBestBidAsk();
                    if (bid_price.raw() != 0 && ask_price.raw() != 0) {
                        riskCheckerGold.update_market(bid_price.raw(), ask_price.raw());
                        auto [bid_depth, ask_depth] = marketMakerGold.sampleDepth(*bookGold);
                        double   slope = marketMakerGold.calcSlope(bid_depth, ask_depth);
                        uint32_t qty   = marketMakerGold.calcQty(bid_depth + ask_depth);
                        marketMakerGold.on_market_update(1, *bookGold, slope, bid_depth, ask_depth, qty);
                    }
                }

                // ── Blue ──────────────────────────────────────────────────────
                const OrderBook* bookBlue = getBook(handler, Symbol(2));
                if (bookBlue) {
                    auto [bid_qty, bid_price, ask_qty, ask_price] = bookBlue->getBestBidAsk();
                    if (bid_price.raw() != 0 && ask_price.raw() != 0) {
                        riskCheckerBlue.update_market(bid_price.raw(), ask_price.raw());
                        auto [bid_depth, ask_depth] = marketMakerBlue.sampleDepth(*bookBlue);
                        double   slope = marketMakerBlue.calcSlope(bid_depth, ask_depth);
                        uint32_t qty   = marketMakerBlue.calcQty(bid_depth + ask_depth);
                        marketMakerBlue.on_market_update(2, *bookBlue, slope, bid_depth, ask_depth, qty);
                    }
                }

                // ── Status print ──────────────────────────────────────────────
                auto printStatus = [](const char* name,
                                    PositionTracker& pos,
                                    ExposureTracker& exp,
                                    PNLTracker&      pnl) {
                    std::cout << "[" << name << "]"
                            << " pos="      << static_cast<int32_t>(pos.getPosition().raw())
                            << " net_exp="  << exp.get_net_exposure()
                            << " buy_exp="  << exp.get_buy_exposure()
                            << " sell_exp=" << exp.get_sell_exposure()
                            << " buy_qty="  << exp.get_outstanding_buy_qty()
                            << " sell_qty=" << exp.get_outstanding_sell_qty()
                            << " rpnl="     << pnl.get_realized_pnl()
                            << " upnl="     << pnl.get_unrealized_pnl()
                            << " total="    << pnl.get_total_pnl()
                            << "\n";
                };

                printStatus("GOLD", positionGold, exposureGold, pnlGold);
                printStatus("BLUE", positionBlue, exposureBlue, pnlBlue);
            } 
        }

        std::cout << std::endl << "Disconnecting sender from exchange..." << std::endl;
        std::cout << "\nShutting down — cancelling all open orders...\n";
        riskCheckerGold.cancel_all_orders();
        riskCheckerBlue.cancel_all_orders();

        auto flattenPosition = [&](PositionTracker& pos, ExposureTracker& exp, int symbol_id, const char* name) {
            int32_t net = static_cast<int32_t>(pos.getPosition().raw());
            if (net == 0) return;

            // If long, sell to flatten; if short, buy to flatten
            SIDE side = (net > 0) ? SIDE::SELL : SIDE::BUY;
            uint32_t qty = static_cast<uint32_t>(std::abs(net));

            // Use the best opposing price to guarantee a fill — cross the spread aggressively
            const OrderBook* book = getBook(handler, Symbol(symbol_id));
            if (!book) {
                std::cerr << "[WARN] No book for " << name << ", cannot flatten\n";
                return;
            }

            auto [bid_qty, bid_price, ask_qty, ask_price] = book->getBestBidAsk();
            uint32_t price = (side == SIDE::SELL) ? bid_price.raw() : ask_price.raw();

            if (price == 0) {
                std::cerr << "[WARN] No valid price for " << name << ", cannot flatten\n";
                return;
            }

            std::cout << "[FLATTEN] " << name << " sending " << (side == SIDE::SELL ? "SELL" : "BUY")
                    << " qty=" << qty << " @ " << price << "\n";

            orderSender.sendNewOrder(
                symbol_id,
                (side == SIDE::SELL) ? SIDE::SELL : SIDE::BUY,
                qty,
                static_cast<int32_t>(price),
                ORDER_FLAGS::NONE
            );
        };

        flattenPosition(positionGold, exposureGold, 1, "GOLD");
        flattenPosition(positionBlue, exposureBlue, 2, "BLUE");

        // Give the exchange a moment to process cancels before we drop the connection
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

        // Drain fill confirmations
        for (int i = 0; i < 100 && orderSender.isConnected(); ++i) {
            orderSender.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        std::cout << "Disconnecting from exchange...\n";
        orderSender.disconnect();
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}