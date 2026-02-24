#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdint>
#include <climits>

void print_usage(const char* program_name) {
    std::cerr << "Usage:" << std::endl;
    std::cerr << "  " << program_name << " volume <symbol> <start_seq> <end_seq>" << std::endl;
    std::cerr << "    Calculates total trade volume for <symbol> where start_seq <= seq_num <= end_seq" << std::endl;
    std::cerr << "    Example: " << program_name << " volume 1 181883590 181883600" << std::endl;
    std::cerr << std::endl;
    std::cerr << "  " << program_name << " bbo <symbol> <seq_num>" << std::endl;
    std::cerr << "    Returns the BBO at or before <seq_num> for <symbol>" << std::endl;
    std::cerr << "    Output: bid_qty bid_price ask_qty ask_price" << std::endl;
    std::cerr << "    Example: " << program_name << " bbo 1 188985660" << std::endl;
}

int query_volume(uint32_t target_symbol, uint32_t start_seq, uint32_t end_seq) {
    std::string trades_file = "../data/trades.csv";

    if (start_seq > end_seq) {
        std::cerr << "Error: start_seq must be <= end_seq" << std::endl;
        return 1;
    }

    std::ifstream file(trades_file);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file: " << trades_file << std::endl;
        return 1;
    }

    // Skip header line
    std::string line;
    std::getline(file, line);

    uint64_t total_volume = 0;
    uint32_t trade_count = 0;
    uint32_t min_seq_found = UINT32_MAX;
    uint32_t max_seq_found = 0;
    
    // Track file's overall range for the target symbol
    uint32_t file_min_seq = UINT32_MAX;
    uint32_t file_max_seq = 0;
    bool symbol_exists = false;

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

        // Track file range for this symbol
        if (symbol == target_symbol) {
            symbol_exists = true;
            if (seq_num < file_min_seq) file_min_seq = seq_num;
            if (seq_num > file_max_seq) file_max_seq = seq_num;
        }

        // Check if this trade matches our criteria (inclusive range)
        if (symbol == target_symbol && seq_num >= start_seq && seq_num <= end_seq) {
            total_volume += trade_qty;
            trade_count++;
            
            if (seq_num < min_seq_found) min_seq_found = seq_num;
            if (seq_num > max_seq_found) max_seq_found = seq_num;
        }
    }

    file.close();

    // Check if symbol exists in file
    if (!symbol_exists) {
        std::cerr << "Error: No trades found for symbol " << target_symbol << " in file" << std::endl;
        return 1;
    }

    std::cout << "Symbol: " << target_symbol << std::endl;
    std::cout << "File Range: [" << file_min_seq << ", " << file_max_seq << "]" << std::endl;
    std::cout << "Requested Range: [" << start_seq << ", " << end_seq << "]" << std::endl;

    // Check if requested range is outside file data
    if (end_seq < file_min_seq) {
        std::cerr << "Warning: Requested range is entirely before available data" << std::endl;
    } else if (start_seq > file_max_seq) {
        std::cerr << "Warning: Requested range is entirely after available data" << std::endl;
    } else if (start_seq < file_min_seq || end_seq > file_max_seq) {
        std::cerr << "Warning: Requested range partially outside available data" << std::endl;
    }
    
    if (trade_count > 0) {
        std::cout << "Actual Range Found: [" << min_seq_found << ", " << max_seq_found << "]" << std::endl;
    }
    
    std::cout << "Trades Found: " << trade_count << std::endl;
    std::cout << "Total Volume: " << total_volume << std::endl;

    return 0;
}

int query_bbo(uint32_t target_symbol, uint32_t target_seq) {
    std::string snapshots_file = "../data/snapshots.csv";

    std::ifstream file(snapshots_file);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file: " << snapshots_file << std::endl;
        return 1;
    }

    // Skip header line
    std::string line;
    std::getline(file, line);

    bool found = false;
    uint32_t best_seq = 0;
    uint32_t bid_qty = 0;
    int32_t bid_price = 0;
    uint32_t ask_qty = 0;
    int32_t ask_price = 0;

    // Track first non-zero seq_num for this symbol
    uint32_t first_valid_seq = UINT32_MAX;
    uint32_t last_valid_seq = 0;
    bool symbol_exists = false;

    // Parse CSV: Symbol,SeqNum,BidQty,BidPrice,AskQty,AskPrice
    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string token;

        // Symbol
        std::getline(ss, token, ',');
        if (token.empty()) continue;
        uint32_t symbol = std::stoul(token);

        // SeqNum
        std::getline(ss, token, ',');
        if (token.empty()) continue;
        uint32_t seq_num = std::stoul(token);

        // Skip if not our symbol
        if (symbol != target_symbol) continue;

        symbol_exists = true;

        // Track first non-zero and last seq_num for this symbol
        if (seq_num != 0) {
            if (seq_num < first_valid_seq) first_valid_seq = seq_num;
            if (seq_num > last_valid_seq) last_valid_seq = seq_num;
        }

        // Skip if seq_num is beyond our target
        if (seq_num > target_seq) continue;

        // BidQty
        std::getline(ss, token, ',');
        uint32_t curr_bid_qty = token.empty() ? 0 : std::stoul(token);

        // BidPrice
        std::getline(ss, token, ',');
        int32_t curr_bid_price = token.empty() ? 0 : std::stol(token);

        // AskQty
        std::getline(ss, token, ',');
        uint32_t curr_ask_qty = token.empty() ? 0 : std::stoul(token);

        // AskPrice
        std::getline(ss, token, ',');
        int32_t curr_ask_price = token.empty() ? 0 : std::stol(token);

        // Keep the record with seq_num <= target_seq that is closest to target_seq
        if (!found || seq_num >= best_seq) {
            found = true;
            best_seq = seq_num;
            bid_qty = curr_bid_qty;
            bid_price = curr_bid_price;
            ask_qty = curr_ask_qty;
            ask_price = curr_ask_price;
        }
    }

    file.close();

    // Check if symbol exists in file
    if (!symbol_exists) {
        std::cerr << "Error: No data found for symbol " << target_symbol << " in file" << std::endl;
        return 1;
    }

    // Check if requested seq is before available data
    if (first_valid_seq != UINT32_MAX && target_seq < first_valid_seq) {
        std::cerr << "Error: Requested seq " << target_seq << " is before available data (first valid seq: " << first_valid_seq << ")" << std::endl;
        return 1;
    }

    // Check if requested seq is after available data
    if (last_valid_seq != 0 && target_seq > last_valid_seq) {
        std::cerr << "Warning: Requested seq " << target_seq << " is after last available data (last seq: " << last_valid_seq << ")" << std::endl;
        std::cerr << "Returning most recent BBO" << std::endl;
    }

    if (!found) {
        std::cerr << "No BBO found for symbol " << target_symbol << " at or before seq " << target_seq << std::endl;
        return 1;
    }

    // Output format: bid_qty bid_price ask_qty ask_price
    std::cout << bid_qty << " " << bid_price << " " << ask_qty << " " << ask_price << std::endl;

    return 0;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    std::string command = argv[1];

    if (command == "volume") {
        if (argc < 5) {
            std::cerr << "Error: volume command requires <symbol> <start_seq> <end_seq>" << std::endl;
            print_usage(argv[0]);
            return 1;
        }
        uint32_t target_symbol = std::stoul(argv[2]);
        uint32_t start_seq = std::stoul(argv[3]);
        uint32_t end_seq = std::stoul(argv[4]);
        return query_volume(target_symbol, start_seq, end_seq);

    } else if (command == "bbo") {
        if (argc < 4) {
            std::cerr << "Error: bbo command requires <symbol> <seq_num>" << std::endl;
            print_usage(argv[0]);
            return 1;
        }
        uint32_t target_symbol = std::stoul(argv[2]);
        uint32_t target_seq = std::stoul(argv[3]);
        return query_bbo(target_symbol, target_seq);

    } else {
        std::cerr << "Error: Unknown command '" << command << "'" << std::endl;
        print_usage(argv[0]);
        return 1;
    }

    return 0;
}