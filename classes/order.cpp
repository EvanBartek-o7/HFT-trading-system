#include order.hpp

Order::Order(int32_t sn, uint32_t p, uint32_t q, int sd)
: seq_num(sn), prc(p), qty(q), side(sd){};