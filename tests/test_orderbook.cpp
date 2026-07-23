#include "orderbook/OrderBook.h"

#include <gtest/gtest.h>

using namespace ob;

// --- Core matching ----------------------------------------------------------

TEST(OrderBook, RestsWhenNoMatch) {
    OrderBook book;
    auto trades = book.addLimitOrder(1, Side::Buy, 100, 10);
    EXPECT_TRUE(trades.empty());
    ASSERT_TRUE(book.bestBid().has_value());
    EXPECT_EQ(*book.bestBid(), 100);
    EXPECT_FALSE(book.bestAsk().has_value());
}

TEST(OrderBook, SimpleFullMatch) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 10);
    auto trades = book.addLimitOrder(2, Side::Buy, 101, 10);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].price, 101);
    EXPECT_EQ(trades[0].quantity, 10u);
    EXPECT_EQ(trades[0].buyOrderId, 2u);
    EXPECT_EQ(trades[0].sellOrderId, 1u);
    EXPECT_EQ(book.numOrders(), 0u);
}

TEST(OrderBook, PartialFillRestsRemainder) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 6);
    auto trades = book.addLimitOrder(2, Side::Buy, 101, 10);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].quantity, 6u);
    ASSERT_TRUE(book.bestBid().has_value());
    EXPECT_EQ(*book.bestBid(), 101);
}

TEST(OrderBook, PriceTimePriority) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 5);   // arrives first
    book.addLimitOrder(2, Side::Sell, 101, 5);   // same price, later
    auto trades = book.addLimitOrder(3, Side::Buy, 101, 5);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].sellOrderId, 1u);        // order #1 fills first
}

TEST(OrderBook, WalksMultiplePriceLevels) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 5);
    book.addLimitOrder(2, Side::Sell, 102, 5);
    auto trades = book.addLimitOrder(3, Side::Buy, 103, 8);
    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].price, 101);
    EXPECT_EQ(trades[0].quantity, 5u);
    EXPECT_EQ(trades[1].price, 102);
    EXPECT_EQ(trades[1].quantity, 3u);
    ASSERT_TRUE(book.bestAsk().has_value());
    EXPECT_EQ(*book.bestAsk(), 102);
}

// --- Cancel -----------------------------------------------------------------

TEST(OrderBook, CancelRemovesOrder) {
    OrderBook book;
    book.addLimitOrder(1, Side::Buy, 100, 10);
    EXPECT_TRUE(book.cancel(1));
    EXPECT_FALSE(book.bestBid().has_value());
    EXPECT_FALSE(book.cancel(1));
}

TEST(OrderBook, CancelledOrderDoesNotMatch) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 10);
    book.cancel(1);
    auto trades = book.addLimitOrder(2, Side::Buy, 101, 10);
    EXPECT_TRUE(trades.empty());
    ASSERT_TRUE(book.bestBid().has_value());
    EXPECT_EQ(*book.bestBid(), 101);
}

// --- Order types: MARKET / IOC / FOK ---------------------------------------

TEST(OrderBook, MarketOrderIgnoresPriceAndDoesNotRest) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 5);
    book.addLimitOrder(2, Side::Sell, 105, 5);
    auto trades = book.submit({3, Side::Buy, OrderType::Market, TimeInForce::IOC, 0, 8});
    ASSERT_EQ(trades.size(), 2u);                // sweeps both levels regardless of price
    EXPECT_EQ(trades[0].price, 101);
    EXPECT_EQ(trades[1].price, 105);
    EXPECT_FALSE(book.bestBid().has_value());    // leftover is NOT rested
}

TEST(OrderBook, IocFillsThenCancelsRemainder) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 4);
    auto trades = book.submit({2, Side::Buy, OrderType::Limit, TimeInForce::IOC, 101, 10});
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].quantity, 4u);
    EXPECT_FALSE(book.bestBid().has_value());    // the other 6 are cancelled, not rested
}

TEST(OrderBook, FokKilledWhenNotFullyFillable) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 4);
    auto trades = book.submit({2, Side::Buy, OrderType::Limit, TimeInForce::FOK, 101, 10});
    EXPECT_TRUE(trades.empty());                 // can't fill all 10 -> no fills at all
    ASSERT_TRUE(book.bestAsk().has_value());
    EXPECT_EQ(*book.bestAsk(), 101);             // resting sell untouched
}

TEST(OrderBook, FokExecutesWhenFullyFillable) {
    OrderBook book;
    book.addLimitOrder(1, Side::Sell, 101, 6);
    book.addLimitOrder(2, Side::Sell, 102, 6);
    auto trades = book.submit({3, Side::Buy, OrderType::Limit, TimeInForce::FOK, 102, 10});
    ASSERT_EQ(trades.size(), 2u);                // 6 @101 + 4 @102 = 10, fully filled
    EXPECT_EQ(trades[0].quantity, 6u);
    EXPECT_EQ(trades[1].quantity, 4u);
}

// --- Modify -----------------------------------------------------------------

TEST(OrderBook, ModifyLosesTimePriority) {
    OrderBook book;
    book.addLimitOrder(1, Side::Buy, 100, 5);    // first in line at 100
    book.addLimitOrder(2, Side::Buy, 100, 5);    // second in line at 100
    book.modify(1, 100, 5);                      // re-price to same level -> goes to back
    // An incoming sell should now hit order #2 first (it inherited priority).
    auto trades = book.addLimitOrder(3, Side::Sell, 100, 5);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].buyOrderId, 2u);
}

// --- Market-data snapshot ---------------------------------------------------

TEST(OrderBook, DepthAggregatesLevels) {
    OrderBook book;
    book.addLimitOrder(1, Side::Buy, 100, 5);
    book.addLimitOrder(2, Side::Buy, 100, 7);    // same level as #1
    book.addLimitOrder(3, Side::Buy,  99, 3);
    auto bids = book.depth(Side::Buy, 5);
    ASSERT_EQ(bids.size(), 2u);
    EXPECT_EQ(bids[0].price, 100);
    EXPECT_EQ(bids[0].quantity, 12u);            // 5 + 7 aggregated
    EXPECT_EQ(bids[0].orders, 2u);
    EXPECT_EQ(bids[1].price, 99);
}
