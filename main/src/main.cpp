#include "main.hpp"

// Global flag for graceful shutdown
volatile sig_atomic_t running = 1;

// Debug flag - set to false to disable debug prints
const bool debug_enable = true;

void signalHandler(int) {
    running = 0;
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
        // Create network manager
        NetworkManager netManager;
        
        // Add multicast subscriptions
        if (!netManager.addMulticast(argv[3], argv[4], argv[5])) {  // snapshot
            return 1;
        }
        if (!netManager.addMulticast(argv[1], argv[2], argv[5])) {  // live
            return 1;
        }
        
        // Setup epoll
        if (!netManager.setupEpoll()) {
            return 1;
        }
        
        // Create market data handler
        MarketDataHandler handler(snapshots_path, trades_path);
        
        std::cout << "\nListening for market data...\n";
        std::cout << "Press Ctrl+C to stop\n\n";
        
        const std::size_t BUFFER_SIZE = 65536;
        
        // TWO SEPARATE BUFFERS
        char snap_buffer[BUFFER_SIZE];
        char live_buffer[BUFFER_SIZE];
        
        std::size_t snap_buf_len = 0;
        std::size_t live_buf_len = 0;
        
        bool store_first_live_seq = true;
        uint32_t first_live_seq_num = 0;
        
        int display_counter = 0;
        int flush_counter = 0;
        
        while (running) {
            int fd = -1;

            // Temporary read buffer
            char temp_buffer[BUFFER_SIZE];
            
            // Read packet in from stream
            ssize_t bytes = netManager.poll(temp_buffer, BUFFER_SIZE, fd);
            
            if (bytes > 0) {
                // Determine stream type by magic number
                bool is_snapshot = false;
                bool is_live = false;

                if (bytes >= sizeof(uint64_t)) {
                    uint64_t magic;
                    std::memcpy(&magic, temp_buffer, sizeof(uint64_t));
                    
                    is_snapshot = (magic == SNAPSHOT_MAGIC_NUMBER);
                    is_live = (magic == MAGIC_NUMBER);
                }

                if (debug_enable) {
                    std::cout << "Stream: " << (is_snapshot ? "SNAPSHOT" : (is_live ? "LIVE" : "UNKNOWN")) << std::endl;
                }

                // Copy to appropriate buffer based on stream type
                if (is_snapshot) {
                    // Copy snapshot packet to snap_buffer
                    if (snap_buf_len + sizeof(ssize_t) + bytes > BUFFER_SIZE) {
                        std::cerr << "Warning: Snapshot buffer overflow, clearing buffer" << std::endl;
                        snap_buf_len = 0;
                    }
                    
                    // Store [length | packet bytes]
                    memcpy(snap_buffer + snap_buf_len, &bytes, sizeof(ssize_t));
                    snap_buf_len += sizeof(ssize_t);
                    memcpy(snap_buffer + snap_buf_len, temp_buffer, bytes);
                    snap_buf_len += bytes;
                    
                    if (debug_enable) {
                        std::cout << "Buffered snapshot packet (" << bytes << " bytes), total buffer: " 
                                  << snap_buf_len << " bytes" << std::endl;
                    }
                    
                } else if (is_live) {
                    // Copy live packet to live_buffer
                    if (live_buf_len + sizeof(ssize_t) + bytes > BUFFER_SIZE) {
                        std::cerr << "Warning: Live buffer overflow, clearing buffer" << std::endl;
                        live_buf_len = 0;
                    }
                    
                    // Store [length | packet bytes]
                    memcpy(live_buffer + live_buf_len, &bytes, sizeof(ssize_t));
                    live_buf_len += sizeof(ssize_t);
                    memcpy(live_buffer + live_buf_len, temp_buffer, bytes);
                    live_buf_len += bytes;

                    if (store_first_live_seq) {
                        // Read seq_num from offset 10 in md_header
                        std::memcpy(&first_live_seq_num, temp_buffer + 10, sizeof(uint32_t));
                        if (debug_enable) {
                            std::cout << "First_live_seq_num: " << first_live_seq_num << std::endl;
                        }
                        store_first_live_seq = false;
                    }
                    
                    if (debug_enable) {
                        std::cout << "Buffered live packet (" << bytes << " bytes), total buffer: " 
                                  << live_buf_len << " bytes" << std::endl;
                    }
                }

                // ====================================================================
                // PROCESSING LOGIC: Process snapshot buffer when we have snapshot data
                // ====================================================================
                if (!handler.isCaughtUp() && is_snapshot && snap_buf_len > 0) {
                    if (debug_enable) {
                        std::cout << "\n=== Processing Snapshot Buffer ===" << std::endl;
                    }
                    
                    // Process all snapshot packets in buffer
                    std::size_t snap_offset = 0;
                    uint32_t snapshot_last_seq = 0;
                    
                    while (snap_offset < snap_buf_len) {
                        ssize_t packet_len;
                        if (snap_offset + sizeof(ssize_t) > snap_buf_len) break;
                        
                        memcpy(&packet_len, snap_buffer + snap_offset, sizeof(ssize_t));
                        snap_offset += sizeof(ssize_t);
                        
                        if (snap_offset + packet_len > snap_buf_len) break;
                        
                        const char* packet_data = snap_buffer + snap_offset;
                        
                        // Process this snapshot packet
                        handler.processPacket(packet_data, packet_len, true);
                        
                        // Update snapshot_last_seq from the most recent snapshot_info
                        snapshot_last_seq = handler.getLastSnapshotSeq().raw();
                        
                        snap_offset += packet_len;
                    }
                    
                    if (debug_enable) {
                        std::cout << "Snapshot last_md_seq_num: " << snapshot_last_seq << std::endl;
                        std::cout << "First buffered live seq_num: " << first_live_seq_num << std::endl;
                    }
                    
                    // Check if snapshot is fresh enough
                    if (snapshot_last_seq < first_live_seq_num) {
                        if (debug_enable) {
                            std::cout << "Snapshot is stale (last_seq=" << snapshot_last_seq 
                                    << " < first_live=" << first_live_seq_num 
                                    << "). Waiting for next snapshot..." << std::endl;
                        }
                        
                        // BUG 3 FIX: clear poisoned order book state before retrying
                        handler.clearBooks();
                        
                        snap_buf_len = 0;
                        continue;
                    }
                    
                    if (debug_enable) {
                        std::cout << "Snapshot is fresh! Processing buffered live messages..." << std::endl;
                    }
                    
                    // ====================================================================
                    // Process live buffer starting from snapshot_last_seq + 1
                    // ====================================================================
                    std::size_t live_offset = 0;
                    uint32_t processed_count = 0;
                    
                    while (live_offset < live_buf_len) {
                        ssize_t packet_len;
                        if (live_offset + sizeof(ssize_t) > live_buf_len) break;
                        
                        memcpy(&packet_len, live_buffer + live_offset, sizeof(ssize_t));
                        live_offset += sizeof(ssize_t);
                        
                        if (live_offset + packet_len > live_buf_len) break;
                        
                        const char* packet_data = live_buffer + live_offset;
                        
                        // Check sequence number
                        uint32_t packet_seq;
                        if (packet_len >= 14) {
                            std::memcpy(&packet_seq, packet_data + 10, sizeof(uint32_t));
                            
                            // Process packets with seq_num > snapshot_last_seq
                            if (packet_seq > snapshot_last_seq) {
                                handler.processPacket(packet_data, packet_len, false);
                                processed_count++;
                                if (debug_enable) {
                                    std::cout << "Processing buffered live packet seq " << packet_seq << std::endl;
                                }
                            } else {
                                if (debug_enable) {
                                    std::cout << "Skipping buffered live packet seq " << packet_seq 
                                            << " (already in snapshot)" << std::endl;
                                }
                            }
                        }
                        
                        live_offset += packet_len;
                    }
                    
                    if (debug_enable) {
                        std::cout << "Processed " << processed_count << " buffered live packets" << std::endl;
                    }
                    std::cout << "Order book is now caught up!" << std::endl;
                    
                    // Clear both buffers
                    snap_buf_len = 0;
                    live_buf_len = 0;
                    
                    // Mark as caught up
                    handler.caught_up_ = true;
                }
                // ====================================================================
                // Once caught up: Process live packets immediately, ignore snapshots
                // ====================================================================
                else if (handler.isCaughtUp()) {
                    if (is_live) {
                        handler.processPacket(temp_buffer, bytes, false);
                    } else if (is_snapshot) {
                        if (debug_enable) {
                            std::cout << "Ignoring snapshot packet (already caught up)" << std::endl;
                        }
                    }
                }

                // Display order book periodically
                if (handler.isCaughtUp()) {
                    display_counter++;
                    if (display_counter >= 10) {
                        display_counter = 0;
                        const auto& books = handler.getBooks();
                        if (!books.empty()) {
                            const auto& [symbol, book] = *books.begin();
                            displayOrderBook(book, symbol);
                            std::cout << "Packets: " << handler.getPacketCount()
                                      << ", Messages: " << handler.getMessageCount()
                                      << ", Last seq: " << handler.getLastLiveSeqNum() << "\n";
                        }
                    }
                    
                    // Flush CSV files periodically
                    flush_counter++;
                    if (flush_counter >= 100) {
                        flush_counter = 0;
                        handler.flushFiles();
                    }
                }
                
                //usleep(1000);  // Small delay to prevent CPU spinning
            }
        }

        // Final flush before exit
        handler.flushFiles();
        
        std::cout << "\nStopped. Packets: " << handler.getPacketCount()
                  << ", Messages: " << handler.getMessageCount()
                  << ", Last seq: " << handler.getLastLiveSeqNum() << "\n";
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}