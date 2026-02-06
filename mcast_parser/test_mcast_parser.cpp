#include <cassert>
#include <cstring>
#include <iostream>

#include "mcast_parser.hpp"

// Define whatever EXPECTED_MAGIC is for the test
constexpr const char EXPECTED_MAGIC[MAGIC_LEN] = "GOIRISH!";

int main()
{
    // 1. Create parser
    mcast_parser parser("239.0.0.1", 0);

    // 2. Build a fake DGram (wire format)
    DGram input{};
    input.header.magic_number = EXPECTED_MAGIC;
    input.header.length       = sizeof(DGram);
    input.header.seq_num      = 42;
    input.header.timestamp    = 123456789;
    input.header.msg_type     = MSG_TYPE::ORDER;

    input.order_id        = 9999;
    input.price           = 10125;
    input.quantity        = 10;
    input.aggressor_side  = SIDE::BUY;

    // 3. Serialize it into a raw buffer
    char buffer[sizeof(DGram)];
    std::memcpy(buffer, &input, sizeof(DGram));

    // 4. Parse it
    parser.parse_dgram(buffer, sizeof(buffer));

    // 5. Validate output
    const DGram& out = parser.output_dgram;

    assert(out.header.magic_number == EXPECTED_MAGIC);
    assert(out.header.seq_num == 42);
    assert(out.order_id == 9999);
    assert(out.price == 10125);
    assert(out.quantity == 10);
    assert(out.aggressor_side == SIDE::BUY);

    std::cout << "mcast_parser test PASSED\n";
    return 0;
}
