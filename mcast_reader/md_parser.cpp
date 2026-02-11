#include "md_parser.hpp"

#include <sstream>
#include <iomanip>
#include <cstring>

/*
    SNAPSHOT WIRE FORMAT (little-endian)

    Header (23 bytes)
    --------------------------------
    uint64  magic        ("SNAPSHOT")
    uint16  length
    uint32  seq
    uint64  timestamp
    uint8   msg_type     (6 = SNAPSHOT)

    Snapshot Body (16 bytes)
    --------------------------------
    uint32 symbol
    uint32 bid_count
    uint32 ask_count
    uint32 last_md_seq
*/

static const uint64_t SNAPSHOT_MAGIC = 0x544f485350414e53ULL; // "SNAPSHOT"
static const uint8_t  SNAPSHOT_TYPE  = 6;
static const size_t   SNAPSHOT_SIZE  = 39;

/* ---------------------------------------------------------- */
/* -------------------- Helper Functions -------------------- */
/* ---------------------------------------------------------- */

std::vector<uint8_t> hex_to_bytes(const std::string& hex)
{
    std::vector<uint8_t> out;
    std::stringstream ss(hex);
    std::string byte;

    while (std::getline(ss, byte, ':')) {
        if (byte.empty()) continue;
        out.push_back(static_cast<uint8_t>(std::stoul(byte, nullptr, 16)));
    }
    return out;
}

uint32_t read_u32(const uint8_t* p)
{
    uint32_t v;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

uint64_t read_u64(const uint8_t* p)
{
    uint64_t v;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

/* ---------------------------------------------------------- */
/* -------------------- Snapshot Parser --------------------- */
/* ---------------------------------------------------------- */

std::string parse_snapshot_hex(const std::string& hex)
{
    std::stringstream out;
    auto bytes = hex_to_bytes(hex);

    size_t off = 0;
    int msg_num = 0;

    while (off + SNAPSHOT_SIZE <= bytes.size())
    {
        const uint8_t* p = bytes.data() + off;

        uint64_t magic     = read_u64(p);
        uint16_t length;
        std::memcpy(&length, p + 8, 2);
        uint32_t seq       = read_u32(p + 10);
        uint64_t ts        = read_u64(p + 14);
        uint8_t  msg_type  = *(p + 22);

        if (magic != SNAPSHOT_MAGIC || msg_type != SNAPSHOT_TYPE)
        {
            out << "[Invalid snapshot at offset " << off << "]\n";
            off += 1;
            continue;
        }

        uint32_t symbol     = read_u32(p + 23);
        uint32_t bid_count  = read_u32(p + 27);
        uint32_t ask_count  = read_u32(p + 31);
        uint32_t last_seq   = read_u32(p + 35);

        out << "----- SNAPSHOT MESSAGE " << (++msg_num) << " -----\n";
        out << "Seq: " << seq << "\n";
        out << "Timestamp: " << ts << "\n";
        out << "Symbol: " << symbol << "\n";
        out << "BidLevels: " << bid_count << "\n";
        out << "AskLevels: " << ask_count << "\n";
        out << "LastMDSeq: " << last_seq << "\n\n";

        off += length;
    }

    if (msg_num == 0)
        out << "No valid snapshot messages found\n";

    return out.str();
}
