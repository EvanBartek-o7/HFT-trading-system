#include "main.hpp"

// Global flag for graceful shutdown
volatile sig_atomic_t running = 1;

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
            std::cout << "Cleared existing " << snapshots_path << std::endl;
        }
    }
    
    if (access(trades_path.c_str(), F_OK) == 0) {
        if (unlink(trades_path.c_str()) != 0) {
            std::cerr << "Failed to remove " << trades_path << ": " << strerror(errno) << std::endl;
        } else {
            std::cout << "Cleared existing " << trades_path << std::endl;
        }
    }
    
    try {
        // Create network manager
        NetworkManager netManager;
        
        // Add multicast subscriptions
        if (!netManager.addMulticast(argv[3], argv[4], argv[5])) {  // replay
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
        char buffer[BUFFER_SIZE]; 

        std::size_t live_buf_len = 0;
        char live_buffer[BUFFER_SIZE];
        bool store_first_live_seq = true;
        uint32_t first_live_seq_num;
        
        int display_counter = 0;
        int flush_counter = 0;
        
        while (running) {
            int fd = -1;

            // Read packet in from stream
            ssize_t bytes = netManager.poll(buffer, BUFFER_SIZE, fd);
            
            if (bytes > 0) {
                // Determine stream type by magic number
                bool is_snapshot = false;
                bool is_live = false;

                if (bytes >= sizeof(uint64_t)) {
                    uint64_t magic;
                    std::memcpy(&magic, buffer, sizeof(uint64_t));
                    
                    is_snapshot = (magic == SNAPSHOT_MAGIC_NUMBER);  // 0x544f485053414e53
                    is_live = (magic == MAGIC_NUMBER);               // 0x2148534952494f47
                }

                std::cout << "Stream: " << (is_snapshot ? "SNAPSHOT" : (is_live ? "LIVE" : "UNKNOWN")) << std::endl;

                std::cout << "Read " << bytes << std::endl;
                for (int b = 0; b < bytes; ++b) {
                    printf("%hhx:", buffer[b]);
                }
                std::cout << std::endl;

                // While a snapshot packet hasn't been processed yet, place live packets into live_buffer
                if (!handler.isCaughtUp()) {
                    // if from live stream, append packet to live buffer
                    if (is_live) {
                        if (live_buf_len + sizeof(ssize_t) + bytes > BUFFER_SIZE) {
                            throw std::runtime_error("Error placing packet into internal live buffer.");
                        }

                        // Store [length | packet bytes] so we can walk the buffer later
                        memcpy(live_buffer + live_buf_len, &bytes, sizeof(ssize_t));
                        live_buf_len += sizeof(ssize_t);
                        memcpy(live_buffer + live_buf_len, buffer, bytes);
                        live_buf_len += bytes;

                        if (store_first_live_seq) {
                            // Read seq_num from offset 10 in md_header
                            std::memcpy(&first_live_seq_num, buffer + 10, sizeof(uint32_t));
                            std::cout << "First_live_seq_num: " << first_live_seq_num << std::endl;
                            store_first_live_seq = false;
                        }
                    }
                    // Snapshot packet found, process it in place to get last_seq_#
                    // Place each new_order message in snapshot packet into order book
                    // Find the message with last_seq_# + 1 in live buffer, place that message and all subsequent orders in orderbook
                    else if (is_snapshot) {
                        // Process snapshot - this will build the initial order book state
                        handler.processPacket(buffer, bytes, true);  // true = is snapshot
                        
                        // Get the target sequence number from the snapshot
                        uint32_t snapshot_last_seq = handler.getLastSnapshotSeq().raw();
                        
                        std::cout << "Snapshot last_md_seq_num: " << snapshot_last_seq << std::endl;
                        std::cout << "First buffered live seq_num: " << first_live_seq_num << std::endl;
                        
                        // Check if snapshot is fresh enough (covers our buffered data)
                        if (snapshot_last_seq < first_live_seq_num) {
                            std::cout << "Snapshot is stale (last_seq=" << snapshot_last_seq 
                                    << " < first_live=" << first_live_seq_num 
                                    << "). Waiting for next snapshot..." << std::endl;
                            
                            
                            // Don't mark as caught up - wait for next snapshot
                            continue;  // Go back to polling for next snapshot
                        }
                        
                        std::cout << "Snapshot is fresh! Processing buffered messages from seq " 
                                << (snapshot_last_seq + 1) << " onwards..." << std::endl;
                        
                        // Now process buffered live messages starting from snapshot_last_seq + 1
                        std::size_t offset = 0;
                        uint32_t processed_count = 0;
                        
                        while (offset < live_buf_len) {
                            // Read the stored packet length
                            ssize_t packet_len;
                            if (offset + sizeof(ssize_t) > live_buf_len) {
                                std::cerr << "Error: incomplete packet length in live buffer" << std::endl;
                                break;
                            }
                            
                            memcpy(&packet_len, live_buffer + offset, sizeof(ssize_t));
                            offset += sizeof(ssize_t);
                            
                            // Validate packet length
                            if (offset + packet_len > live_buf_len) {
                                std::cerr << "Error: incomplete packet data in live buffer" << std::endl;
                                break;
                            }
                            
                            // Get pointer to the packet data
                            const char* packet_data = live_buffer + offset;
                            
                            // Check the sequence number of this packet
                            uint32_t packet_seq;
                            if (packet_len >= 14) {  // Ensure we can read seq_num at offset 10
                                std::memcpy(&packet_seq, packet_data + 10, sizeof(uint32_t));
                                
                                // Process packets with seq_num > snapshot_last_seq
                                if (packet_seq > snapshot_last_seq) {
                                    handler.processPacket(packet_data, packet_len, false);  // false = is live
                                    processed_count++;
                                    std::cout << "Processing buffered packet seq " << packet_seq << std::endl;
                                } else {
                                    std::cout << "Skipping buffered packet seq " << packet_seq 
                                            << " (already in snapshot)" << std::endl;
                                }
                            }
                            
                            offset += packet_len;
                        }
                        
                        std::cout << "Processed " << processed_count << " buffered live packets" << std::endl;
                        std::cout << "Order book is now caught up!" << std::endl;
                        
                        // Clear the live buffer now that we've processed it
                        live_buf_len = 0;
                        memset(live_buffer, 0, BUFFER_SIZE);
                        
                        // Mark as caught up
                        handler.caught_up_ = true;
                    }
                }
                // If the orderbook is caught up, process all live packets while ignoring snapshot packets
                else if (handler.isCaughtUp()) {
                    if (is_live) {
                        handler.processPacket(buffer, bytes, false);  // false = is live
                    }
                    else if (is_snapshot) {
                        // IGNORE snapshot packets once caught up - don't process them!
                        std::cout << "Ignoring snapshot packet (already caught up)" << std::endl;
                    }
                }

                // Display order book periodically
                if (handler.isCaughtUp()) {
                    display_counter++;
                    if (display_counter >= 2) {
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
                    // flush_counter++;
                    if (flush_counter >= 100) {
                        flush_counter = 0;
                        handler.flushFiles();
                    }
                }
                
                usleep(1000);  // Small delay to prevent CPU spinning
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