#include "orderbook/OrderBook.h"

#include <iterator>   // std::prev

namespace ob {

void OrderBook::rest(const Order& order) {
    if (order.side == Side::Buy) {
        PriceLevel& level = bids_[order.price];
        level.push_back(order);
        index_[order.id] = Location{Side::Buy, order.price, std::prev(level.end())};
    } else {
        PriceLevel& level = asks_[order.price];
        level.push_back(order);
        index_[order.id] = Location{Side::Sell, order.price, std::prev(level.end())};
    }
}

std::vector<Trade> OrderBook::submit(const OrderRequest& req) {
    std::vector<Trade> trades;

    // Fill-Or-Kill: unless the WHOLE order can fill right now, do nothing.
    // We check first (without touching the book) so a rejected FOK has no effect.
    if (req.tif == TimeInForce::FOK) {
        const Quantity fillable = (req.side == Side::Buy)
            ? fillableQuantity(asks_, req.side, req.type, req.price, req.quantity)
            : fillableQuantity(bids_, req.side, req.type, req.price, req.quantity);
        if (fillable < req.quantity)
            return trades;                  // killed — no partial fills
    }

    Order incoming{req.id, req.side, req.type, req.price, req.quantity};

    // 1) Match against the opposite side of the book.
    if (req.side == Side::Buy)
        match(incoming, asks_, trades);
    else
        match(incoming, bids_, trades);

    // 2) Decide what to do with any unfilled remainder.
    //    Only a GTC LIMIT order rests; MARKET / IOC / (fully-filled FOK) do not.
    const bool shouldRest = incoming.quantity > 0
                         && incoming.type == OrderType::Limit
                         && req.tif == TimeInForce::GTC;
    if (shouldRest)
        rest(incoming);

    return trades;
}

std::vector<Trade> OrderBook::addLimitOrder(OrderId id, Side side, Price price, Quantity quantity) {
    return submit(OrderRequest{id, side, OrderType::Limit, TimeInForce::GTC, price, quantity});
}

bool OrderBook::cancel(OrderId id) {
    auto found = index_.find(id);
    if (found == index_.end())
        return false;                       // unknown / already filled / already cancelled

    const Location& loc = found->second;
    if (loc.side == Side::Buy) {
        auto levelIt = bids_.find(loc.price);
        levelIt->second.erase(loc.it);      // O(1): erase this exact order from its queue
        if (levelIt->second.empty())
            bids_.erase(levelIt);           // clean up an empty price level
    } else {
        auto levelIt = asks_.find(loc.price);
        levelIt->second.erase(loc.it);
        if (levelIt->second.empty())
            asks_.erase(levelIt);
    }
    index_.erase(found);
    return true;
}

std::vector<Trade> OrderBook::modify(OrderId id, Price newPrice, Quantity newQuantity) {
    auto found = index_.find(id);
    if (found == index_.end())
        return {};                          // nothing to modify

    const Side side = found->second.side;
    cancel(id);                             // remove the old order...
    // ...and re-submit it. Going to the back of the (possibly new) price level is
    // deliberate: changing price or increasing size forfeits time priority, which
    // is how real matching engines discourage gaming the queue.
    return submit(OrderRequest{id, side, OrderType::Limit, TimeInForce::GTC, newPrice, newQuantity});
}

std::optional<Price> OrderBook::bestBid() const {
    if (bids_.empty()) return std::nullopt;
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::bestAsk() const {
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
}

std::vector<Level> OrderBook::depth(Side side, std::size_t levels) const {
    std::vector<Level> out;
    out.reserve(levels);

    auto collect = [&](const auto& book) {
        for (const auto& [price, queue] : book) {
            if (out.size() >= levels) break;
            Quantity total = 0;
            for (const auto& order : queue) total += order.quantity;
            out.push_back(Level{price, total, queue.size()});
        }
    };

    if (side == Side::Buy) collect(bids_);
    else                   collect(asks_);
    return out;
}

} // namespace ob
