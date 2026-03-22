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
        
        std::cout << "\nListening for market data...\n";
        std::cout << "Press Ctrl+C to stop\n\n";
        
        const std::size_t BUFFER_SIZE = 65536;
        char temp_buffer[BUFFER_SIZE];
        
        while (running) {
            int fd = -1;

            // Temporary read buffer
            char temp_buffer[BUFFER_SIZE];
            
            // Read packet in from stream
            ssize_t bytes = netManager.poll(temp_buffer, BUFFER_SIZE, fd);
            
            // if (bytes > 0) {
            //     std::cout << "Read " << bytes << std::endl;
            //          for (int b = 0; b < bytes; ++b) {
            //              printf("%hhx:", temp_buffer[b]);
            //         }
            //         std::cout << std::endl;
            // }
        }
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}