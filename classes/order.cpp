#include <iostream>

class Order{
public:
    int seq_num;
    int prc;
    int qty;
    int side;

    Order(int sn, int p, int q, int sd){
        this->seq_num = sn;
        this->prc = p;
        this->qty = q;
        this->side = sd;
    }
        
};
