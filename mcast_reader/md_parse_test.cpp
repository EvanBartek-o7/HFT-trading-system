#include <iostream>
#include "md_parser.hpp"

int main()
{
    std::string hex =
    //"53:4e:41:50:53:48:4f:54:27:0:0:0:0:0:e1:d2:72:a0:f7:73:6:0:6:1:0:0:0:9:0:0:0:7:0:0:0:38:60:aa:a:"
    "53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:99:df:72:a0:f7:73:6:0:1:de:a6:6e:64:f7:73:6:0:1:0:0:0:1:62:0:0:0:b6:2b:0:0:0:";
    std::cout << "Testing parse_snapshot_hex with input: " << hex << std::endl;

    std::cout << parse_snapshot_hex(hex);
}
