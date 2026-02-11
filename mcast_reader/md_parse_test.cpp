#include <iostream>
#include "md_parser.hpp"
#include "mcast_parser.hpp"

int main()
{
    std::string hex =
   "53:4e:41:50:53:48:4f:54:27:0:0:0:0:0:e1:d2:72:a0:f7:73:6:0:6:1:0:0:0:9:0:0:0:7:0:0:0:38:60:aa:a:";
    //"53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:99:df:72:a0:f7:73:6:0:1:de:a6:6e:64:f7:73:6:0:1:0:0:0:1:62:0:0:0:b6:2b:0:0:0:";
    //"53:4e:41:50:53:48:4f:54:27:0:0:0:0:0:83:7c:a:47:f7:73:6:0:6:2:0:0:0:9:0:0:0:7:0:0:0:70:5f:aa:a:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:c9:8e:a:47:f7:73:6:0:1:e3:7c:da:e6:f6:73:6:0:2:0:0:0:1:64:0:0:0:a5:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:dd:8e:a:47:f7:73:6:0:1:a0:95:aa:e8:f6:73:6:0:2:0:0:0:1:50:0:0:0:a5:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:fb:8e:a:47:f7:73:6:0:1:b:47:84:3b:f7:73:6:0:2:0:0:0:1:5a:0:0:0:a5:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:1a:8f:a:47:f7:73:6:0:1:b9:d2:d9:e6:f6:73:6:0:2:0:0:0:1:3c:0:0:0:a0:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:2e:8f:a:47:f7:73:6:0:1:5a:3c:da:e6:f6:73:6:0:2:0:0:0:1:28:0:0:0:a0:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:4c:8f:a:47:f7:73:6:0:1:b6:db:da:e6:f6:73:6:0:2:0:0:0:1:46:0:0:0:a0:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:60:8f:a:47:f7:73:6:0:1:1c:c6:7e:40:f7:73:6:0:2:0:0:0:1:32:0:0:0:a0:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:88:8f:a:47:f7:73:6:0:1:1e:e3:a8:18:c4:71:3:0:2:0:0:0:1:2:0:0:0:3c:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:9c:8f:a:47:f7:73:6:0:1:9f:e:75:1f:b3:71:3:0:2:0:0:0:1:1:0:0:0:28:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:d8:8f:a:47:f7:73:6:0:1:a6:a4:da:e6:f6:73:6:0:2:0:0:0:2:64:0:0:0:be:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:f6:8f:a:47:f7:73:6:0:1:67:b7:aa:e8:f6:73:6:0:2:0:0:0:2:50:0:0:0:be:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:a:90:a:47:f7:73:6:0:1:87:67:84:3b:f7:73:6:0:2:0:0:0:2:5a:0:0:0:be:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:1e:90:a:47:f7:73:6:0:1:f0:33:da:e6:f6:73:6:0:2:0:0:0:2:3c:0:0:0:c3:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:3c:90:a:47:f7:73:6:0:1:ce:44:da:e6:f6:73:6:0:2:0:0:0:2:28:0:0:0:c3:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:50:90:a:47:f7:73:6:0:1:1d:fe:da:e6:f6:73:6:0:2:0:0:0:2:46:0:0:0:c3:0:0:0:0:53:4e:41:50:53:48:4f:54:2d:0:0:0:0:0:64:90:a:47:f7:73:6:0:1:f7:e5:7e:40:f7:73:6:0:2:0:0:0:2:32:0:0:0:c3:0:0:0:0:";

    auto bytes = hex_to_bytes(hex);
    std::cout << "Converted " << bytes.size() << " bytes from hex\n";


    // First try using the original parse_snapshot_hex function
    std::cout << "\nUsing original parse_snapshot_hex:\n";
    std::cout << parse_snapshot_hex(hex);

    mcast_parser parser("239.0.0.1", 0);
    
        // Parse the packet using mcast_parser
    try {
        std::vector<ParsedPacket> parsed_packets = parser.parse_packet(
            reinterpret_cast<const char*>(bytes.data()), 
            bytes.size()
        );
        
        std::cout << "Parsed " << parsed_packets.size() << " packet(s)\n";
        
        // Print each parsed packet
        for (size_t i = 0; i < parsed_packets.size(); i++) {
            const ParsedPacket& packet = parsed_packets[i];
            std::cout << "\n--- Packet " << i + 1 << " ---\n";
            std::cout << "Sequence number: " << packet.seq_num << "\n";
            std::cout << "Message type: " << static_cast<int>(packet.msg_type) << "\n";
            
            // Check what type of message is in the variant
            if (std::holds_alternative<snapshot_info>(packet.message)) {
                std::cout << "Message type: snapshot_info\n";
                const snapshot_info& snap = std::get<snapshot_info>(packet.message);
                // You'll need to check what fields are available in snapshot_info
                // For example:
                // std::cout << "Symbol: " << snap.symbol << "\n";
                // std::cout << "Bid levels: " << snap.bid_levels << "\n";
                // etc.
            } else if (std::holds_alternative<new_order>(packet.message)) {
                std::cout << "Message type: new_order\n";
            } else if (std::holds_alternative<delete_order>(packet.message)) {
                std::cout << "Message type: delete_order\n";
            } else if (std::holds_alternative<modify_order>(packet.message)) {
                std::cout << "Message type: modify_order\n";
            } else if (std::holds_alternative<trade>(packet.message)) {
                std::cout << "Message type: trade\n";
            } else if (std::holds_alternative<trade_summary>(packet.message)) {
                std::cout << "Message type: trade_summary\n";
            } else if (std::holds_alternative<std::monostate>(packet.message)) {
                std::cout << "Message type: empty (monostate)\n";
            }
        }
        
    } catch (const std::exception& e) {
        std::cout << "Error parsing with mcast_parser: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
