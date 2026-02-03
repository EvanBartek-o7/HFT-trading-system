#include <iostream>
#include <unordered_map>
#include <list>

class PriceLevel {
public:
    int price;
    int total_qty;
    int num_orders;

    // FIFO order priority
    std::list<int> order_list;

    // order_id -> quantity
    std::unordered_map<int, int> order_qty;

    PriceLevel(int p)
        : price(p), total_qty(0), num_orders(0) {}

    void Add(int oid, int qty);
    void Del(int oid);
    void Mod(int oid, int new_qty);
    void Trade(int oid, int qty, bool filled);

    int get_qty() const {
        return total_qty;
    }
};

void PriceLevel::Add(int oid, int qty) {
    if (order_qty.count(oid)) {
        return; // order already exists
    }

    order_list.push_back(oid);
    order_qty[oid] = qty;

    total_qty += qty;
    num_orders++;
}

void PriceLevel::Del(int oid) {
    auto it = order_qty.find(oid);
    if (it == order_qty.end()) {
        return;
    }

    int qty = it->second;
    total_qty -= qty;
    num_orders--;

    order_qty.erase(it);
    order_list.remove(oid);  // O(n), fine for now
}

void PriceLevel::Mod(int oid, int new_qty) {
    auto it = order_qty.find(oid);
    if (it == order_qty.end()) {
        return;
    }

    int old_qty = it->second;
    total_qty += (new_qty - old_qty);

    it->second = new_qty;

    // move to back of queue
    order_list.remove(oid);
    order_list.push_back(oid);
}

void PriceLevel::Trade(int oid, int qty, bool filled) {
    auto it = order_qty.find(oid);
    if (it == order_qty.end()) {
        return;
    }

    int& order_q = it->second;

    if (qty > order_q) {
        qty = order_q; // clamp
    }

    // reduce total quantity
    total_qty -= qty;

    if (filled || qty == order_q) {
        // fully filled
        order_qty.erase(it);
        order_list.remove(oid);
        num_orders--;
    } else {
        // partial fill
        order_q -= qty;

        // move order to back
        order_list.remove(oid);
        order_list.push_back(oid);
    }
}

