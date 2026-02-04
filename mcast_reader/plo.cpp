#include <iostream>
#include <list>

class PriceLevel {
public:
    int price;
    int total_qty;
    int num_orders;

    // FIFO order priority
    std::list<int> order_list;


    PriceLevel(int p, int tq, int no, int oid){
        this->price = p;
        this->total_qty = tq;
        this->num_orders = no;
        this->order_list.push_back(oid);
    }


    int ADD(int oid, int qty);
    int DEL(int oid, int qty);
    int MOD(int oid, int new_qty);
    int TRD(int oid, int qty, bool filled);

    int get_qty() const {
        return total_qty;
    }

};

int PriceLevel::ADD(int oid, int qty) {
    //error checks
    if (qty <= 0) return 1;
    
    //increment quantity
    this->total_qty += qty;
    
    //increment order nums
    this->num_orders++;

    //push oid to order queue
    unsigned long length = this->order_list.size();
    this->order_list.push_back(oid);
    if (length == order_list.size()) return 2; //order did not push

    num_orders++;
    return 0;
}

int PriceLevel::DEL(int oid, int qty) {
    //error check
    if (this->total_qty < qty){
        return 1;
    }
    
    //delete from order list
    unsigned long length = this->order_list.size();
    this->order_list.remove(oid);  // O(n), fine for now
    if (length == this->order_list.size()) return 2; //order did not delete (oid)
    
    //decerement total qty and num orders
    this->total_qty -= qty;
    this->num_orders--;
    return 0;
    
}

int PriceLevel::MOD(int oid, int delta_qty) {
   //error checks

   //change quantity by delta
   int old_qty = this->total_qty;
   if (old_qty + delta_qty < 0){
       return 1;
   }
   else{
       this->total_qty += delta_qty;
   }


   //move oid to back of list
   unsigned long length = this->order_list.size();
   this->order_list.remove(oid);
   this->order_list.push_back(oid);
   if (length != this->order_list.size()) return 2;
   

   return 0;
}

int PriceLevel::TRD(int oid, int qty, bool filled) {
    //error check
    if (this->total_qty < qty) return 1;

    //decrement traded quantity
    total_qty -= qty;
    
    if (filled) {
        // fully filled
        unsigned long length = this->order_list.size();
        this->order_list.remove(oid);
        if (length != this->order_list.size()) return 2;
        num_orders--;
    }
    return 0;
}

