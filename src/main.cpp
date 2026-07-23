#include "orderbook/OrderBook.h"

#include <iostream>
#include <string>

using namespace ob;

static std::string show(std::optional<Price> p) {
    return p ? std::to_string(*p) : std::string("none");
}

static void printTrades(const std::vector<Trade>& trades) {
    if (trades.empty()) {
        std::cout << "  (no trades)\n";
        return;
    }
    for (const auto& t : trades)
        std::cout << "  TRADE  qty=" << t.quantity << " @ " << t.price
                  << "   (buy #" << t.buyOrderId << "  x  sell #" << t.sellOrderId << ")\n";
}

static void printBook(const OrderBook& book) {
    std::cout << "  ASKS:\n";
    auto asks = book.depth(Side::Sell, 5);
    for (auto it = asks.rbegin(); it != asks.rend(); ++it)
        std::cout << "    " << it->price << "  x " << it->quantity
                  << "  (" << it->orders << " orders)\n";
    std::cout << "  ---- spread ----\n  BIDS:\n";
    for (const auto& lvl : book.depth(Side::Buy, 5))
        std::cout << "    " << lvl.price << "  x " << lvl.quantity
                  << "  (" << lvl.orders << " orders)\n";
}

int main() {
    OrderBook book;

    std::cout << "== Seed the book with resting orders ==\n";
    book.addLimitOrder(1, Side::Sell, 102, 10);
    book.addLimitOrder(2, Side::Sell, 101, 8);
    book.addLimitOrder(3, Side::Buy,   99, 5);
    book.addLimitOrder(4, Side::Buy,   98, 12);
    printBook(book);

    std::cout << "\n== MARKET buy 12 (ignores price, sweeps best asks) ==\n";
    printTrades(book.submit({10, Side::Buy, OrderType::Market, TimeInForce::IOC, 0, 12}));
    std::cout << "  best ask now = " << show(book.bestAsk()) << "\n";

    std::cout << "\n== IOC buy 100 @ 102 (fills what it can, cancels the rest) ==\n";
    printTrades(book.submit({11, Side::Buy, OrderType::Limit, TimeInForce::IOC, 102, 100}));
    std::cout << "  resting orders = " << book.numOrders() << " (nothing left over rested)\n";

    std::cout << "\n== FOK buy 50 @ 99 (can't fully fill -> killed, no effect) ==\n";
    printTrades(book.submit({12, Side::Buy, OrderType::Limit, TimeInForce::FOK, 99, 50}));

    std::cout << "\n== MODIFY order #4: 98 -> 100 (re-prices, loses time priority) ==\n";
    printTrades(book.modify(4, 100, 12));
    std::cout << "  best bid now = " << show(book.bestBid()) << "\n";

    std::cout << "\n== Final book ==\n";
    printBook(book);
    return 0;
}
