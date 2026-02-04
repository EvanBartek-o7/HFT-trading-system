#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <fcntl.h>

#include <vector>
#include <cstdlib>
#include <iostream>
#include <cstdio>
#include <cstring>

#include "PriceLevel.h" 
#include "Order.h"

int main(int argc, char* argv[]) {

    //mcast live reader -> constantly wrties to a live queue (buffer of parsed_command structs) 
    //mcast snap reader -> one time writes to a snap queue (buffer of parsed_command structs)

    // when mcast snap reader is done, (queue is filled up to specified sequence number), delete all objs in
        // qlive up to that sequence number
    

    // ----Start coding here---
    
    // Comparator for max-heap (bids): highest price first
    auto bidComparator = [](PriceLevel* a, PriceLevel* b) {
        return a->price < b->price;  // Max-heap: lower priority for smaller prices
    };
    
    // Comparator for min-heap (asks): lowest price first
    auto askComparator = [](PriceLevel* a, PriceLevel* b) {
        return a->price > b->price;  // Min-heap: lower priority for larger prices
    };

    // Max-heap for bids: contains instances of PriceLevel*, ordered by price (highest first)
    std::priority_queue<PriceLevel*, std::vector<PriceLevel*>, decltype(bidComparator)> maxBidHeap(bidComparator);

    // Min-heap for asks: contains instances of PriceLevel*, ordered by price (lowest first)
    std::priority_queue<PriceLevel*, std::vector<PriceLevel*>, decltype(askComparator)> minAskHeap(askComparator);

    // Hashmap: order_id -> Order struct (tracks order details)
    std::unordered_map<int, Order> orderIdToOrderMap;

    // Hashmap: price -> PriceLevel* (single map since bids and asks can never exist at same price)
    std::unordered_map<int, PriceLevel*> priceToPLOMap;

    // FillBook 


    return 0;
}
