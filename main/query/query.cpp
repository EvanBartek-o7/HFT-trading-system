#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdint>

void print_usage(const char* program_name) {
    std::cerr << "Usage: " << program_name << " <symbol> <start_seq> <end_seq>" << std::endl;
    std::cerr << "Example: " << program_name << " 1 181883590 181883600" << std::endl;
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        print_usage(argv[0]);
        return 1;
    }

    uint32_t target_symbol = std::stoul(argv[1]);
    uint32_t start_seq = std::stoul(argv[2]);
    uint32_t end_seq = std::stoul(argv[3]);
    std::string trades_file = ".//data/trades.csv";

    std::ifstream file(trades_file);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file: " << trades_file << std::endl;
        return 1;
    }

    // Skip header line
    std::string line;
    std::getline(file, line);

    uint64_t total_qty = 0;
    uint32_t trade_count = 0;

    // Parse CSV: SeqNum,OrderID,Symbol,AggressorSide,TradeQty,TradePrice,Timestamp
    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string token;

        // SeqNum
        std::getline(ss, token, ',');
        uint32_t seq_num = std::stoul(token);

        // OrderID (skip)
        std::getline(ss, token, ',');

        // Symbol
        std::getline(ss, token, ',');
        uint32_t symbol = std::stoul(token);

        // AggressorSide (skip)
        std::getline(ss, token, ',');

        // TradeQty
        std::getline(ss, token, ',');
        uint32_t trade_qty = std::stoul(token);

        // Check if this trade matches our criteria
        if (symbol == target_symbol && seq_num >= start_seq && seq_num <= end_seq) {
            total_qty += trade_qty;
            trade_count++;
        }
    }

    file.close();

    std::cout << "Symbol: " << target_symbol << std::endl;
    std::cout << "Sequence Range: " << start_seq << " - " << end_seq << std::endl;
    std::cout << "Trades Found: " << trade_count << std::endl;
    std::cout << "Total Quantity: " << total_qty << std::endl;

    return 0;
}