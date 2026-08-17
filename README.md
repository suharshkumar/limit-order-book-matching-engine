# Limit Order Book & Matching Engine (C++17)

A limit order book with a price-time-priority matching engine, written from
scratch. This is the data structure sitting at the centre of every exchange.

It handles the order types you'd actually see (`LIMIT`, `MARKET`, `IOC`, `FOK`),
cancel and modify, O(1) average cancels, L2 depth snapshots, and there's a
latency benchmark plus an Avellaneda-Stoikov market-making simulation on top.

## What it supports

| Capability | Notes |
|---|---|
| Order types | `LIMIT`, `MARKET` |
| Time-in-force | `GTC` (rest), `IOC` (fill then cancel rest), `FOK` (all-or-nothing) |
| Cancel | O(1) average, via an order-id to location index |
| Modify | cancel-replace, which correctly loses time priority |
| Market data | best bid/ask plus aggregated L2 depth snapshots |
| Benchmark | throughput and p50/p99/p99.9 latency |

## Design choices

Prices are integer ticks (`int64_t`) rather than doubles. Floating-point prices
accumulate rounding error and you end up with two "equal" prices that don't
compare equal, which breaks the book in ways that are miserable to debug.

Bid and ask levels live in a `std::map` with custom comparators, so the best
price is always `begin()`. Orders within a price level sit in a `std::list`,
which gives FIFO time priority and keeps iterators valid, so a cancel can jump
straight to its node. The order-id lookup is an `unordered_map<OrderId,
Location>` holding those iterators, which is what makes cancels O(1) instead of
a scan.

The matcher itself is one templated routine used for both sides. Buy and sell
matching differ only in the price comparator, so writing it twice would just be
two places to get it wrong.

## Matching rules

1. Price priority: an incoming buy matches the lowest ask first, and the other
   way round for sells.
2. Time priority: within one price level, the earliest resting order fills first.
3. Trades execute at the resting order's price.
4. Unfilled quantity only rests for a `GTC` limit order. `MARKET` and `IOC`
   discard it, and `FOK` is all-or-nothing.

## Benchmark

1,000,000 random orders, single thread, `-O3`, Apple Silicon. Roughly half of
them cross and trade.

```
throughput     : 6.45 M orders/sec
latency  p50   :   125 ns
latency  p90   :   291 ns
latency  p99   :   583 ns
latency  p99.9 :  1208 ns
```

Numbers move around by machine. The multi-microsecond outliers come from
`std::map`/`std::list` node allocation, which is what the memory-pool item on
the roadmap is for. Reproduce with `./build/benchmark 1000000`.

## Market making (Avellaneda-Stoikov)

A market maker earns the spread but picks up inventory risk doing it. The
[Avellaneda-Stoikov model](include/orderbook/MarketMaker.h) gives you the
optimal quotes: skew around a reservation price that leans away from whatever
inventory you're holding, with a spread that widens with volatility, risk
aversion and time remaining.

`market_maker` runs a Monte Carlo comparison against a naive fixed-spread maker:

```
Maker                  | mean PnL | PnL std | inv RMS | max |inv| | PnL/inv-risk
Avellaneda-Stoikov     |    62.49 |    7.20 |    1.58 |       13  | 39.67
Symmetric (naive)      |    64.95 |   14.23 |    6.00 |       32  | 10.83
```

Almost the same spread PnL, but A-S carries about 4x less inventory and half the
PnL variance, so 3.7x better risk-adjusted. That's the whole point of it:
inventory control, not edge.

## Build & run

```bash
cmake -S . -B build
cmake --build build

./build/demo               # walk-through of every order type (src/main.cpp)
./build/benchmark 1000000  # latency + throughput report
./build/market_maker       # Avellaneda-Stoikov vs naive market-making sim
ctest --test-dir build     # 18 unit tests
```

Needs CMake 3.14+ and a C++17 compiler. GoogleTest gets fetched automatically.

## Layout

```
include/orderbook/   Order.h, OrderBook.h, MarketMaker.h   (API + matcher + A-S)
src/                 OrderBook.cpp, main.cpp, market_maker_sim.cpp
bench/               benchmark.cpp
tests/               test_orderbook.cpp, test_market_maker.cpp   (GoogleTest)
```

## Roadmap

- [ ] Memory-pool allocator for order nodes, to kill the hot-path `new`/`delete`
      and cut tail latency
- [ ] Swap `std::map` for an array of price buckets and measure what it buys
- [ ] Replay real market data (NASDAQ ITCH or the LOBSTER sample feed)
- [ ] Single-producer lock-free ingress queue
