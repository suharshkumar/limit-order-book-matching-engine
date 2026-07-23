#pragma once

#include <cstddef>
#include <cstdint>

namespace ob {

// Prices are stored as INTEGER ticks (e.g. price in paise/cents), never as double.
// Floating-point prices break exact equality comparisons and accumulate rounding
// error — a classic bug in trading systems. Integers are exact and faster.
using Price    = std::int64_t;
using Quantity = std::uint64_t;
using OrderId  = std::uint64_t;

enum class Side { Buy, Sell };

// LIMIT rests at a chosen price; MARKET takes whatever price the book offers.
enum class OrderType { Limit, Market };

// Time-in-force: what to do with any quantity that can't fill immediately.
//   GTC  Good-Til-Cancelled  — rest the remainder in the book (default).
//   IOC  Immediate-Or-Cancel — fill what you can now, cancel the rest.
//   FOK  Fill-Or-Kill        — fill the WHOLE order now or do nothing at all.
enum class TimeInForce { GTC, IOC, FOK };

// How a caller asks the book to do something. Sensible defaults let simple
// callers write `submit({id, Side::Buy, .price=101, .quantity=10})`.
struct OrderRequest {
    OrderId     id;
    Side        side;
    OrderType   type     = OrderType::Limit;
    TimeInForce tif      = TimeInForce::GTC;
    Price       price    = 0;   // required for LIMIT; ignored for MARKET
    Quantity    quantity = 0;
};

// A single order living in (or arriving at) the book.
// `quantity` is the *remaining* quantity — it shrinks as the order fills.
struct Order {
    OrderId   id;
    Side      side;
    OrderType type;
    Price     price;
    Quantity  quantity;
};

// A match between a buyer and a seller.
struct Trade {
    OrderId  buyOrderId;
    OrderId  sellOrderId;
    Price    price;      // executes at the RESTING order's price (price-time priority)
    Quantity quantity;
};

// One aggregated price level, as a market-data feed would publish it (L2).
struct Level {
    Price       price;
    Quantity    quantity;   // total resting size at this price
    std::size_t orders;     // how many orders make up that size
};

} // namespace ob
