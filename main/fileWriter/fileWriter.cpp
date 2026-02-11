#include "fileWriter.hpp"
#include <filesystem>
#include <iomanip>

// =====================
// FileWriter (snapshots)
// =====================

FileWriter::FileWriter(const std::string& path) {
    bool exists = std::filesystem::exists(path);

    out_.open(path, std::ios::app);
    if (!out_) {
        throw std::runtime_error("Failed to open file: " + path);
    }

    if (!exists) {
        out_ << "Symbol,SeqNum,BidQty,BidPrice,AskQty,AskPrice\n";
    }
}

void FileWriter::write(const FileWriterRecord& rec) {
    out_ << rec.symbol.raw() << ','
         << rec.seq_num << ','
         << rec.bid_qty.raw() << ','
         << rec.bid_price.raw() << ','
         << rec.ask_qty.raw() << ','
         << rec.ask_price.raw() << '\n';
}

// =====================
// TradeWriter (trades)
// =====================

TradeWriter::TradeWriter(const std::string& path) {
    bool exists = std::filesystem::exists(path);

    out_.open(path, std::ios::app);
    if (!out_) {
        throw std::runtime_error("Failed to open file: " + path);
    }

    if (!exists) {
        out_ << "SeqNum,OrderID,Symbol,AggressorSide,TradeQty,TradePrice,Timestamp\n";
    }
}

void TradeWriter::write(const TradeRecord& rec) {
    out_ << rec.seq_num << ','
         << rec.order_id.raw() << ','
         << rec.symbol.raw() << ','
         << rec.aggressor_side << ','
         << rec.trade_qty.raw() << ','
         << rec.trade_price.raw() << ','
         << rec.timestamp << '\n';
}