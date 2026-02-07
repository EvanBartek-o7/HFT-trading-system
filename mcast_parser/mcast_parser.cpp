#include "mcast_parser.hpp"
#include <cstring>   // std::memcpy, std::memset

// static_assert(sizeof(md_header) == EXPECTED_HEADER_SIZE);
// static_assert(sizeof(DGram) == EXPECTED_DGRAM_SIZE);

mcast_parser::mcast_parser(const std::string& mcast_ip, int flag)
    : multicast_ip_(mcast_ip),
      is_snapshot_(flag)
{
    clear_dgram();
}

void mcast_parser::parse_dgram(const char* buffer, size_t length)
{
    /*
    struct md_header {
        uint64_t magic_number;
        uint16_t length;
        uint32_t seq_num;
        uint64_t timestamp;
        MSG_TYPE msg_type;
    } __attribute__((packed));

    struct DGram {
        md_header header;

        uint64_t order_id;
        int32_t  price;
        uint32_t quantity;
        SIDE     aggressor_side;
    }; __attribute__((packed));

    */

    clear_dgram();

    if (!buffer) {
        return;
    }

    const md_header* hdr = reinterpret_cast<const md_header*>(buffer);

    std::memcpy(&dgram, buffer, sizeof(DGram));
    output_dgram = dgram; // Output buffer
}


void mcast_parser::clear_dgram()
{
    std::memset(buffer_, 0, sizeof(buffer_));
    std::memset(&dgram, 0, sizeof(DGram));
    std::memset(&output_dgram, 0, sizeof(DGram));
}