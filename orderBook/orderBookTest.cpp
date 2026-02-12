#include <gtest/gtest.h>
#include "orderBook.hpp"


// Message Builders
static new_order N(uint64_t id, SIDE side, uint32_t qty, int32_t px) {
new_order m{};
m.order_id = id;
m.symbol = 1;
m.side = side;
m.quantity = qty;
m.price = px;
return m;
}

static delete_order D(uint64_t id) {
delete_order m{};
m.order_id = id;
return m;
}

static modify_order M(uint64_t id, SIDE side, uint32_t qty, int32_t px) {
modify_order m{};
m.order_id = id;
m.side = side;
m.quantity = qty;
m.price = px;
return m;
}

static trade T(uint64_t id, uint32_t qty, int32_t px) {
trade m{};
m.order_id = id;
m.quantity = qty;
m.price = px;
return m;
}


// BASIC INSERT / DELETE / MODIFY / TRADE
TEST(Core, InsertDeleteModifyTradeLifecycle) {
OrderBook ob;


EXPECT_EQ(ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000)), OB_SUCCESS);
EXPECT_EQ(ob.handleModifyOrder(M(1, SIDE::BUY, 150, 1010)), OB_SUCCESS);
EXPECT_EQ(ob.handleTrade(T(1, 50, 1010)), OB_SUCCESS);
EXPECT_EQ(ob.handleDeleteOrder(D(1)), OB_SUCCESS);

EXPECT_EQ(ob.getBestBid(), nullptr);


}


// FIFO INSIDE PRICE LEVEL
TEST(FIFO, OrdersExecuteInArrivalOrder) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 50, 1000));
ob.handleNewOrder(N(2, SIDE::BUY, 50, 1000));

// Trade first order fully
ob.handleTrade(T(1, 50, 1000));

auto bestBid = ob.getBestBid();
ASSERT_NE(bestBid, nullptr);

// Remaining order should be order #2
EXPECT_EQ(bestBid->total_qty.raw(), 50);
EXPECT_EQ(bestBid->num_orders, 1);


}


// MULTI ORDER SAME PRICE
TEST(PriceLevel, MultipleOrdersAggregateCorrectly) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000));
ob.handleNewOrder(N(2, SIDE::BUY, 200, 1000));
ob.handleNewOrder(N(3, SIDE::BUY, 300, 1000));

auto bestBid = ob.getBestBid();
ASSERT_NE(bestBid, nullptr);

EXPECT_EQ(bestBid->total_qty.raw(), 600);
EXPECT_EQ(bestBid->num_orders, 3);


}


// HEAP CLEANUP / STALE PRICE LEVEL
TEST(Heap, StalePriceLevelRemovedAfterAllOrdersGone) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000));
ob.handleDeleteOrder(D(1));

auto bestBid = ob.getBestBid();
EXPECT_EQ(bestBid, nullptr);


}


// SPREAD EDGE CASES
TEST(Spread, CorrectSpreadAfterUpdates) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000));
ob.handleNewOrder(N(2, SIDE::SELL, 100, 1050));
EXPECT_EQ(ob.getSpread(), 50);

ob.handleModifyOrder(M(1, SIDE::BUY, 100, 1020));
EXPECT_EQ(ob.getSpread(), 30);


}

TEST(Spread, EmptyBookReturnsZero) {
OrderBook ob;
EXPECT_EQ(ob.getSpread(), -1);
}


// ERROR HANDLING
TEST(Errors, DeleteUnknownOrder) {
OrderBook ob;
EXPECT_EQ(ob.handleDeleteOrder(D(999)), OB_ERR_ORDER_NOT_FOUND);
}

TEST(Errors, ModifyUnknownOrder) {
OrderBook ob;
EXPECT_EQ(ob.handleModifyOrder(M(1, SIDE::BUY, 10, 1000)),
OB_ERR_ORDER_NOT_FOUND);
}

TEST(Errors, TradeUnknownOrder) {
OrderBook ob;
EXPECT_EQ(ob.handleTrade(T(1, 10, 1000)),
OB_ERR_ORDER_NOT_FOUND);
}

TEST(Errors, DuplicateOrderRejected) {
OrderBook ob;
EXPECT_EQ(ob.handleNewOrder(N(1, SIDE::BUY, 10, 1000)), OB_SUCCESS);
EXPECT_EQ(ob.handleNewOrder(N(1, SIDE::BUY, 10, 1000)),
OB_ERR_DUPLICATE_ORDER);
}


// FULL FILL REMOVES PRICE LEVEL
TEST(Fill, FullFillRemovesLevel) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::SELL, 100, 1100));
ob.handleTrade(T(1, 100, 1100));

EXPECT_EQ(ob.getBestAsk(), nullptr);


}


// MODIFY MOVES BETWEEN PRICE LEVELS
TEST(Modify, OrderMovesToNewPriceLevel) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000));
ob.handleModifyOrder(M(1, SIDE::BUY, 100, 1050));

auto bestBid = ob.getBestBid();
ASSERT_NE(bestBid, nullptr);
EXPECT_EQ(bestBid->price.raw(), 1050);


}


// CLEAR BOOK
TEST(Book, ClearRemovesEverything) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000));
ob.handleNewOrder(N(2, SIDE::SELL, 100, 1100));

ob.clear();

EXPECT_EQ(ob.getBestBid(), nullptr);
EXPECT_EQ(ob.getBestAsk(), nullptr);
EXPECT_EQ(ob.getSpread(), -1);


}


// STRESS TEST (SAFE FOR CI)
TEST(Stress, InsertModifyTradeDeleteManyOrders) {
OrderBook ob;


const int NORDERS = 10000;

for (int i = 1; i <= NORDERS; ++i)
    ob.handleNewOrder(N(i, SIDE::BUY, 100, 1000 + (i % 10)));

for (int i = 1; i <= NORDERS; ++i)
    ob.handleModifyOrder(M(i, SIDE::BUY, 150, 1010));

for (int i = 1; i <= NORDERS; ++i)
    ob.handleTrade(T(i, 150, 1010));

EXPECT_EQ(ob.getBestBid(), nullptr);


}


// FIFO PARTIAL FILLS
TEST(FIFO, PartialFillKeepsOrderAtFront) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 100, 1000));
ob.handleNewOrder(N(2, SIDE::BUY, 100, 1000));

ob.handleTrade(T(1, 50, 1000));

auto bestBid = ob.getBestBid();
ASSERT_NE(bestBid, nullptr);

EXPECT_EQ(bestBid->total_qty.raw(), 150);
EXPECT_EQ(bestBid->num_orders, 2);


}


// PRICE CROSSING (BEST BID/ASK ORDERING)
TEST(BookOrdering, BestBidHighestBestAskLowest) {
OrderBook ob;


ob.handleNewOrder(N(1, SIDE::BUY, 10, 1000));
ob.handleNewOrder(N(2, SIDE::BUY, 10, 1020));
ob.handleNewOrder(N(3, SIDE::BUY, 10, 1010));

ob.handleNewOrder(N(4, SIDE::SELL, 10, 1100));
ob.handleNewOrder(N(5, SIDE::SELL, 10, 1080));
ob.handleNewOrder(N(6, SIDE::SELL, 10, 1090));

EXPECT_EQ(ob.getBestBid()->price.raw(), 1020);
EXPECT_EQ(ob.getBestAsk()->price.raw(), 1080);


}
