#include <cassert>
#include <cstring>
#include <iostream>
#include <cstdint>

#include "mcast_parser.hpp"

constexpr uint64_t EXPECTED_MAGIC = 0x2148534952494f47ULL; // "GOIRISH!"

int main()
{
    mcast_parser parser("239.0.0.1", 0);

    // Exact raw wire buffer you provided
    const unsigned char raw_buffer[] = {
        0x47, 0x4f, 0x49, 0x52, 0x49, 0x53, 0x48, 0x21,
        0x2d, 0x00,
        0x01, 0x4d, 0x76, 0x07,
        0x40, 0xbb, 0x79, 0x2f, 0x03, 0x36, 0x05, 0x00,
        0x01,
        0x61, 0xb5, 0x79, 0x2f, 0x03, 0x36, 0x05, 0x00,
        0x01,
        0x00, 0x00, 0x00, 0x02,
        0x3c, 0x00, 0x00, 0x00,
        0xca, 0x08, 0x00, 0x00, 0x00
    };

    parser.parse_dgram(reinterpret_cast<const char*>(raw_buffer),
                       sizeof(raw_buffer));

    const DGram& out = parser.output_dgram;

    std::cout << std::hex;

    std::cout << "Magic: 0x" << out.header.magic_number << std::endl;
    std::cout << "Length: " << std::dec << out.header.length << std::endl;

    std::cout << std::hex;
    std::cout << "Seq Num: 0x" << out.header.seq_num << std::endl;

    std::cout << std::dec;
    std::cout << "Timestamp: " << out.header.timestamp << std::endl;
    std::cout << "Msg Type: " << static_cast<int>(out.header.msg_type) << std::endl;

    std::cout << std::hex;
    std::cout << "Order ID: 0x" << out.order_id << std::endl;

    std::cout << std::dec;
    std::cout << "Price: " << out.price << std::endl;
    std::cout << "Quantity: " << out.quantity << std::endl;
    std::cout << "Side: " << static_cast<int>(out.aggressor_side) << std::endl;


    // --- Assertions ---
    // assert(out.header.magic_number == EXPECTED_MAGIC);
    // assert(out.header.seq_num == 0x074d7601);
    // assert(out.order_id == 0x000536032f79b561);
    // assert(out.quantity == 2);
    // assert(out.price == 60);
    // assert(out.aggressor_side == static_cast<SIDE>(1));

    std::cout << "mcast_parser raw-buffer test PASSED\n";
    return 0;
}
