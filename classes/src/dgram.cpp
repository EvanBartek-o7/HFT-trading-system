#include "dgram.hpp"

// Magic numbers - match the actual wire format (little-endian)
constexpr uint64_t MAGIC_NUMBER = 
    (static_cast<uint64_t>(MAGIC_BYTES[0]) << 0) |
    (static_cast<uint64_t>(MAGIC_BYTES[1]) << 8) |
    (static_cast<uint64_t>(MAGIC_BYTES[2]) << 16) |
    (static_cast<uint64_t>(MAGIC_BYTES[3]) << 24) |
    (static_cast<uint64_t>(MAGIC_BYTES[4]) << 32) |
    (static_cast<uint64_t>(MAGIC_BYTES[5]) << 40) |
    (static_cast<uint64_t>(MAGIC_BYTES[6]) << 48) |
    (static_cast<uint64_t>(MAGIC_BYTES[7]) << 56);

// SNAPSHOT magic: "SNAPSHOT" in ASCII
constexpr uint64_t SNAPSHOT_MAGIC_NUMBER = 
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[0]) << 0) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[1]) << 8) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[2]) << 16) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[3]) << 24) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[4]) << 32) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[5]) << 40) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[6]) << 48) |
    (static_cast<uint64_t>(SNAPSHOT_MAGIC_BYTES[7]) << 56);
