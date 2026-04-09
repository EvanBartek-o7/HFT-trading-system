#include "main.hpp"

// Strategy Parameters
MMParams params {
    .base_qty        = 10,
    .max_qty         = 50,
    .depth_levels    = 5,
    .min_book_qty    = 20,

    .max_position    = 1000,
    .skew_threshold  = 20,
    .skew_factor     = 0.1,

    .slope_factor    = 0.5,
    .slope_threshold = 0.2,

    .min_edge        = 1,
    .max_edge        = 5,
    .stale_ticks     = 2,

    .slop_enabled    = true,
    .slop_min_ticks  = 1,
    .slop_max_ticks  = 3,
    .slop_min_qty    = 1,
    .slop_max_qty    = 5,
};

// Risk System
RiskLimits riskLimits {
    .max_order_qty        = 1000,
    .max_qty_per_side     = 100,
    .max_exposure         = 2000,
    .min_price            = 300,
    .max_price            = 1000,
    .max_price_bands      = 0.05,
    .max_position         = 1000,
    .max_orders_per_second = 50,
    .max_orders_per_seq   = 5,
    .max_unacked_orders   = 20,
    .shutdown_min_pnl     = -200,
    .shutdown_max_position = 1500,
};

// Global flag for graceful shutdown
volatile sig_atomic_t running = 1;

// Debug flag - set to false to disable debug prints
const bool debug_enable = false;

void signalHandler(int) {
    running = 0;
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
    
    // Display asks (ascending order - top 10)
    const auto& asks = book.getAsks();
    int ask_count = 0;
    for (auto it = asks.rbegin(); it != asks.rend() && ask_count < 10; ++it, ++ask_count) {
        const auto& [price, level] = *it;
        std::cout << "  " << std::setw(8) << price << " | "
                  << std::setw(6) << level.total_quantity << " | "
                  << std::setw(5) << level.order_count << "\n";
    }
    
    std::cout << "  ========= SPREAD =========\n";
    
    // Display bids (descending order - top 20)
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
    
    // Create output directory
    if (mkdir("../data", 0755) != 0 && errno != EEXIST) {
        std::cerr << "Failed to create data directory: " << strerror(errno) << std::endl;
        return 1;
    }
    
    // Clear existing CSV files
    const std::string snapshots_path = "../data/snapshots.csv";
    const std::string trades_path = "../data/trades.csv";
    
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

        // Create network manager
        NetworkManager netManager;

        // Document trades and orders
        const std::string snapshots_path = "../data/snapshots.csv";
        const std::string trades_path = "../data/trades.csv";
        
        // Add multicast subscriptions
        if (!netManager.addMulticast(argv[1], argv[2], argv[5])) {  // live
            return 1;
        }
        if (!netManager.addMulticast(argv[3], argv[4], argv[5])) {  // snapshot
            return 1;
        }
        
        // Setup epoll
        if (!netManager.setupEpoll()) {
            return 1;
        }
        
        std::cout << "\nListening for market data...\n";
        std::cout << "Press Ctrl+C to stop\n\n";
        
        const std::size_t BUFFER_SIZE = 65536;

        // Store lives that were recorded before first snapshot packet and offset of each
        char live_packets_buffer[BUFFER_SIZE];

        // Track how many bytes and how many packets are queued in live_packets_buffer
        std::size_t live_buffer_offset = 0;
        // After draining live_packets_buffer, record the last seq num replayed
        uint32_t last_replayed_seq = 0;
        
        // For checking gaps in sequence numbers, different from last_replayed_seq
        uint32_t last_live_seq = 0;

        // Data Handler
        MarketDataHandler handler(snapshots_path, trades_path);

        /* RISK CHECK (CHANGE TO HAVE ONE PER SYMBOL) */

        // Position Tracking Objects
        OrderEntryClient orderSender;

        PositionTracker positionGold;
        PNLTracker pnlGold(positionGold);
        ExposureTracker exposureGold(orderSender, positionGold, 1);

        PositionTracker positionBlue;
        PNLTracker pnlBlue(positionBlue);
        ExposureTracker exposureBlue(orderSender, positionBlue, 2);

        // Strategy 
        Strategy marketMakerGold(positionGold, orderSender, params, exposureGold);
        Strategy marketMakerBlue(positionBlue, orderSender, params, exposureBlue);

        // Risk System
        RiskSystem riskCheckerGold(marketMakerGold, orderSender, positionGold, exposureGold, riskLimits);
        RiskSystem riskCheckerBlue(marketMakerBlue, orderSender, positionBlue, exposureBlue, riskLimits);

        riskCheckerGold.wire_callbacks(1);
        riskCheckerBlue.wire_callbacks(2);   

        // Connect to the exchange through TCP to send orders
        int orderTester = 0;
        if (!orderSender.connect()) {
            throw std::runtime_error("Failed to connect order sender to exchange."); 
        }
        
        while (running) {
            // Begin polling responses from exchange
            orderSender.poll();

            int fd = -1;
            char temp_buffer[BUFFER_SIZE];
            memset(temp_buffer, 0, sizeof(temp_buffer));

            ssize_t bytes = netManager.poll(temp_buffer, BUFFER_SIZE, fd);

            if (bytes > 0) {
                // PRINT PACKET 
                // std::cout << "[RAW] fd=" << fd << " bytes=" << bytes << " | ";
                // for (ssize_t b = 0; b < bytes; ++b) {
                //     printf("%02hhx:", temp_buffer[b]);
                // }
                // std::cout << "\n";

                const md_header* hdr = reinterpret_cast<const md_header*>(temp_buffer);

                if (hdr->magic_number == MAGIC_NUMBER) {
                    if (!handler.isCaughtUp()) {
                        // Store live packet to live_packets_buffer with it's length if orderBook not caught up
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
                        // Caught up, just process live packets in place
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

                        // Process any stored live packets from the buffer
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

                                // Track seq num of each replayed packet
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
                    else {
                        // std::cout << "Snapshot already processed" << std::endl;
                    }
                }

                uint32_t cur_seq = static_cast<uint32_t>(hdr->seq_num);

                if (debug_enable) std::cout << "Current sequence number: " << cur_seq << std::endl;

                // Check if previous sequence number was skipped
                if (hdr->magic_number == MAGIC_NUMBER && handler.isCaughtUp()) {
                    cur_seq = static_cast<uint32_t>(hdr->seq_num);

                    if (last_live_seq != 0 && cur_seq != last_live_seq + 1) {
                        std::cerr << "[WARN] Sequence gap detected: expected seq="
                                << (last_live_seq + 1)
                                << " but got seq=" << cur_seq
                                << " (missed " << (cur_seq - last_live_seq - 1) << " packets)\n";
                        // Could trigger re-subscription to snapshot here to re-sync
                    }

                    last_live_seq = cur_seq;
                }

                // ----------------------------------------------------------------
                // EVALUATION / STRATEGY / RISK  — runs every loop, not just on rx
                // ----------------------------------------------------------------
                if (!handler.isCaughtUp()) continue;

                // --- BLUE ---
                riskCheckerBlue.on_seq_update();

                // const OrderBook* bookBlue = getBook(handler, Symbol(2));
                // if (bookBlue) {
                //     auto [bid_qty, bid_price, ask_qty, ask_price] = bookBlue->getBestBidAsk();
                //     std::cout << "[BLUE] best_bid:" << bid_qty.raw() << " @ " << bid_price.raw() << " best_ask: " << ask_qty.raw() << " @ " << ask_price.raw() << "\n";

                //     if (bid_price.raw() != 0 && ask_price.raw() != 0) {
                //         riskCheckerBlue.update_market(bid_price.raw(), ask_price.raw());

                //         if (orderTester == 20) {
                //             Price new_order_prc = Price(1000);
                //             Quantity new_order_qty = Quantity(20);
                //             bool valid_send = riskCheckerBlue.check_order(SIDE::SELL, new_order_qty.raw(), new_order_prc.raw());

                //             if (valid_send) {
                //                 uint64_t our_new_order = orderSender.sendNewOrder(2, SIDE::SELL, new_order_qty.raw(), new_order_prc.raw());
                //             }

                //             orderTester = 0;
                //         } else {
                //             orderTester++;
                //         }
                //     }
                // }

                // --- GOLD ---
                riskCheckerGold.on_seq_update();

                const OrderBook* bookGold = getBook(handler, Symbol(1));
                if (bookGold) {
                    auto [bid_qty, bid_price, ask_qty, ask_price] = bookGold->getBestBidAsk();

                    if (bid_price.raw() != 0 && ask_price.raw() != 0) {
                        riskCheckerGold.update_market(bid_price.raw(), ask_price.raw());

                        // Sample depth, compute slope and qty externally, then drive strategy
                        auto [bid_depth, ask_depth] = marketMakerGold.sampleDepth(*bookGold);
                        double   slope = marketMakerGold.calcSlope(bid_depth, ask_depth);
                        uint32_t qty   = marketMakerGold.calcQty(bid_depth + ask_depth);
                        marketMakerGold.on_market_update(1, *bookGold, slope, bid_depth, ask_depth, qty);
                    }
                }

                // --- STATUS PRINT ---
                std::cout << "[BLUE]"
                        << " pos=" << static_cast<int32_t>(positionBlue.getPosition().raw())
                        << " net_exp="  << exposureBlue.get_net_exposure()
                        << " buy_exp="  << exposureBlue.get_buy_exposure()
                        << " sell_exp=" << exposureBlue.get_sell_exposure()
                        << " buy_qty="  << exposureBlue.get_outstanding_buy_qty()
                        << " sell_qty=" << exposureBlue.get_outstanding_sell_qty()
                        << " pnl="      << pnlBlue.get_realized_pnl()
                        << "\n";

                std::cout << "[GOLD]"
                        << " pos=" << static_cast<int32_t>(positionGold.getPosition().raw())
                        << " net_exp="  << exposureGold.get_net_exposure()
                        << " buy_exp="  << exposureGold.get_buy_exposure()
                        << " sell_exp=" << exposureGold.get_sell_exposure()
                        << " buy_qty="  << exposureGold.get_outstanding_buy_qty()
                        << " sell_qty=" << exposureGold.get_outstanding_sell_qty()
                        << " pnl="      << pnlGold.get_realized_pnl()
                        << "\n";
            } 
        }

        // Disconnect order sender
        std::cout << std::endl << "Disconnecting sender from exchange..." << std::endl;
        orderSender.disconnect();
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}