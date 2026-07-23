#pragma once

#include "orderbook/Order.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace ob {

// A price level is a FIFO (time-ordered) queue of resting orders at ONE price.
// We use std::list because its iterators stay valid when other elements are
// inserted/erased — that lets us store an iterator per order for O(1) cancels.
using PriceLevel = std::list<Order>;

class OrderBook {
public:
    // --- Order entry --------------------------------------------------------

    // The full entry point: supports LIMIT/MARKET and GTC/IOC/FOK.
    // Returns the trades generated. Any unfilled remainder rests only for a
    // GTC limit order; IOC/MARKET discard it; FOK executes fully or not at all.
    std::vector<Trade> submit(const OrderRequest& req);

    // Convenience wrapper for the common case: a resting (GTC) limit order.
    std::vector<Trade> addLimitOrder(OrderId id, Side side, Price price, Quantity quantity);

    // Cancel a resting order by id. Returns true if found & removed. O(1) average.
    bool cancel(OrderId id);

    // Cancel-and-replace. NOTE: a modified order goes to the BACK of its new
    // price level — i.e. it LOSES time priority, exactly as real exchanges treat
    // a price change or size increase. Returns any trades the replacement caused.
    std::vector<Trade> modify(OrderId id, Price newPrice, Quantity newQuantity);

    // --- Market data --------------------------------------------------------

    std::optional<Price> bestBid() const;
    std::optional<Price> bestAsk() const;

    // Top `levels` aggregated price levels for one side (an L2 snapshot).
    std::vector<Level> depth(Side side, std::size_t levels) const;

    std::size_t numOrders() const { return index_.size(); }

private:
    // Bids sorted HIGH -> LOW, so the best (highest) bid is bids_.begin().
    std::map<Price, PriceLevel, std::greater<Price>> bids_;
    // Asks sorted LOW -> HIGH, so the best (lowest) ask is asks_.begin().
    std::map<Price, PriceLevel, std::less<Price>>    asks_;

    // Index for O(1) cancels: order id -> exactly where that order lives.
    struct Location {
        Side                 side;
        Price                price;
        PriceLevel::iterator it;
    };
    std::unordered_map<OrderId, Location> index_;

    // Rest a still-live order into its own side of the book.
    void rest(const Order& order);

    // Match an incoming order against the opposite side of the book.
    // `OppBook` is asks_ (for an incoming buy) or bids_ (for an incoming sell).
    // Templated so we write the matching logic ONCE for both sides — the only
    // real difference is the price comparator, handled by `incomingIsBuy`.
    template <typename OppBook>
    void match(Order& incoming, OppBook& opposite, std::vector<Trade>& trades);

    // How much of `want` could an incoming order fill right now, without
    // mutating the book? Used to pre-check a FOK order before executing it.
    template <typename OppBook>
    Quantity fillableQuantity(const OppBook& opposite, Side side, OrderType type,
                              Price price, Quantity want) const;

    // Does an incoming order cross a resting level priced at `levelPrice`?
    static bool crosses(bool incomingIsBuy, bool isMarket, Price incomingPrice, Price levelPrice) {
        if (isMarket) return true;                       // market takes any price
        return incomingIsBuy ? (incomingPrice >= levelPrice)
                             : (incomingPrice <= levelPrice);
    }
};

template <typename OppBook>
void OrderBook::match(Order& incoming, OppBook& opposite, std::vector<Trade>& trades) {
    const bool incomingIsBuy = (incoming.side == Side::Buy);
    const bool isMarket      = (incoming.type == OrderType::Market);

    // Keep matching against the best opposite price until we can't.
    while (incoming.quantity > 0 && !opposite.empty()) {
        auto        bestLevel  = opposite.begin();   // best price sits at begin()
        const Price levelPrice = bestLevel->first;

        if (!crosses(incomingIsBuy, isMarket, incoming.price, levelPrice))
            break;

        PriceLevel& queue = bestLevel->second;

        // Consume the FIFO queue at this level (earliest order first = time priority).
        while (incoming.quantity > 0 && !queue.empty()) {
            Order&         resting = queue.front();
            const Quantity fill    = std::min(incoming.quantity, resting.quantity);

            trades.push_back(Trade{
                incomingIsBuy ? incoming.id : resting.id,   // buyOrderId
                incomingIsBuy ? resting.id  : incoming.id,  // sellOrderId
                levelPrice,                                 // trade at resting price
                fill});

            incoming.quantity -= fill;
            resting.quantity  -= fill;

            if (resting.quantity == 0) {
                index_.erase(resting.id);   // resting order fully filled -> gone
                queue.pop_front();
            }
        }

        if (queue.empty())
            opposite.erase(bestLevel);      // drop the now-empty price level
    }
}

template <typename OppBook>
Quantity OrderBook::fillableQuantity(const OppBook& opposite, Side side, OrderType type,
                                     Price price, Quantity want) const {
    const bool incomingIsBuy = (side == Side::Buy);
    const bool isMarket      = (type == OrderType::Market);

    Quantity available = 0;
    for (const auto& [levelPrice, queue] : opposite) {
        if (!crosses(incomingIsBuy, isMarket, price, levelPrice))
            break;                          // levels are sorted; nothing further crosses
        for (const auto& resting : queue) {
            available += resting.quantity;
            if (available >= want) return want;   // enough — no need to keep counting
        }
    }
    return available;
}

} // namespace ob
