#include "mcast_parser.hpp"
#include <cstring>   // std::memcpy, std::memset

static_assert(sizeof(md_header) == EXPECTED_HEADER_SIZE);
static_assert(sizeof(DGram) == EXPECTED_DGRAM_SIZE);

mcast_parser::mcast_parser(const std::string& mcast_ip, int flag)
    : multicast_ip_(mcast_ip),
      is_snapshot_(flag)
{
    std::memset(buffer_, 0, sizeof(buffer_));
    std::memset(&dgram, 0, sizeof(DGram));
    std::memset(&output_dgram, 0, sizeof(DGram));
}

void mcast_parser::parse_dgram(const char* buffer, size_t length)
{
    clear_dgram();

    if (!buffer) {
        return;
    }

    // Safe copy from wire into properly-aligned object
    std::memcpy(&dgram, buffer + offset, sizeof(DGram));

    // Optional sanity checks
    if (dgram.header.magic_number != EXPECTED_MAGIC) {
        break; // or continue, or drop packet
    }

    output_dgram = dgram; // Output buffer
}


void mcast_parser::clear_dgram()
{
    std::memset(&dgram, 0, sizeof(DGram));
    std::memset(&output_dgram, 0, sizeof(DGram));
}
