#include "orderbook/MarketMaker.h"

#include <gtest/gtest.h>

using namespace ob;

TEST(MarketMaker, ReservationPriceLeansAgainstInventory) {
    AvellanedaStoikov as(0.1, 2.0, 1.5, 1.0);
    const double mid = 100.0;
    // Long inventory -> quote below mid to shed risk; short -> above.
    EXPECT_LT(as.quote(mid, +5.0, 0.0).reservationPrice, mid);
    EXPECT_GT(as.quote(mid, -5.0, 0.0).reservationPrice, mid);
    // Flat inventory -> reservation price sits at the mid.
    EXPECT_NEAR(as.quote(mid, 0.0, 0.0).reservationPrice, mid, 1e-9);
}

TEST(MarketMaker, SpreadIsPositiveAndBidBelowAsk) {
    AvellanedaStoikov as(0.1, 2.0, 1.5, 1.0);
    const Quotes q = as.quote(100.0, 0.0, 0.0);
    EXPECT_LT(q.bid, q.ask);
    EXPECT_GT(q.ask - q.bid, 0.0);
}

TEST(MarketMaker, SpreadShrinksToFloorAtTerminalTime) {
    AvellanedaStoikov as(0.1, 2.0, 1.5, 1.0);
    const Quotes q = as.quote(100.0, 0.0, 1.0);      // t == T, no time left
    EXPECT_NEAR(q.ask - q.bid, as.terminalSpread(), 1e-9);
}

TEST(MarketMaker, WiderSpreadWithMoreTimeRemaining) {
    AvellanedaStoikov as(0.1, 2.0, 1.5, 1.0);
    const double early = as.quote(100.0, 0.0, 0.0).ask - as.quote(100.0, 0.0, 0.0).bid;
    const double late  = as.quote(100.0, 0.0, 0.9).ask - as.quote(100.0, 0.0, 0.9).bid;
    EXPECT_GT(early, late);                           // more time -> more risk -> wider
}

TEST(MarketMaker, SymmetricMakerIgnoresInventory) {
    SymmetricMaker sym(0.5);
    const Quotes a = sym.quote(100.0, 0.0, 0.0);
    const Quotes b = sym.quote(100.0, 99.0, 0.5);     // huge inventory, same quotes
    EXPECT_EQ(a.bid, b.bid);
    EXPECT_EQ(a.ask, b.ask);
    EXPECT_NEAR(a.bid, 99.5, 1e-9);
    EXPECT_NEAR(a.ask, 100.5, 1e-9);
}
