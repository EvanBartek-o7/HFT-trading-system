#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdint>

int main() {
    std::string filename = "./data/snapshots.csv";
    uint32_t seq_start, seq_end, symbol_filter;
    std::cout << "Enter symbol to filter (e.g., 1 or 2): ";
    std::cin >> symbol_filter;
    std::cout << "Enter start sequence number: ";
    std::cin >> seq_start;
    std::cout << "Enter end sequence number: ";
    std::cin >> seq_end;

    std::ifstream file(filename);
    if (!file) {
        std::cerr << "Failed to open file: " << filename << "\n";
        return 1;
    }

    std::string line;
    // Skip header
    std::getline(file, line);

    uint64_t total_volume = 0;

    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string cell;

        uint32_t symbol, seq_num;
        double bid_price, ask_price;
        uint32_t bid_qty, ask_qty;
        uint64_t cumulative_volume;

        // Symbol
        std::getline(ss, cell, ',');
        symbol = std::stoul(cell);

        // SeqNum
        std::getline(ss, cell, ',');
        seq_num = std::stoul(cell);

        // Skip other fields until CumulativeVolume
        std::getline(ss, cell, ','); // BidPrice
        std::getline(ss, cell, ','); // BidQty
        std::getline(ss, cell, ','); // AskPrice
        std::getline(ss, cell, ','); // AskQty

        // CumulativeVolume
        std::getline(ss, cell, ',');
        cumulative_volume = std::stoull(cell);

        // Count volume only within the range and matching the symbol
        if (seq_num >= seq_start && seq_num <= seq_end && symbol == symbol_filter) {
            total_volume += cumulative_volume;
        }
    }

    std::cout << "Total volume traded for symbol " << symbol_filter
              << " between seq " << seq_start
              << " and " << seq_end << " is " << total_volume << "\n";

    return 0;
}
