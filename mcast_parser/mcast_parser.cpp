#include "mcast_parser.hpp"

#include <cstring>   // std::memcpy, std::memset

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
    // Figure out how to read from mcast channel (specified by is_snapshot_ flag)

    // CHANGE AWAY FROM INSTANTIATION AFTER TMRW

    while (1) {
        if (buffer) {   
            for (size_t i = 0; i < length; i++) {
                
            }
        }
    }
}

void mcast_parser::clear_dgram()
{
    std::memset(&dgram, 0, sizeof(DGram));
    std::memset(&output_dgram, 0, sizeof(DGram));
}
