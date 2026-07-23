# Limit Order Book & Matching Engine (C++17)

A from-scratch **limit order book** with a **price-time-priority matching engine** — the
core data structure at the heart of every exchange and electronic trading venue.

Supports real order types (`LIMIT`, `MARKET`, `IOC`, `FOK`), cancel and modify,
**O(1) average-time cancels**, L2 depth snapshots, a latency benchmark harness, and
an **Avellaneda-Stoikov market-making** simulation.

## Features

| Capability | Notes |
|---|---|
| Order types | `LIMIT`, `MARKET` |
| Time-in-force | `GTC` (rest), `IOC` (fill then cancel rest), `FOK` (all-or-nothing) |
| Cancel | O(1) average via an order-id → location index |
| Modify | cancel-replace that correctly **loses time priority** |
| Market data | best bid/ask + aggregated **L2 depth** snapshots |
| Benchmark | throughput + p50/p99/p99.9 latency harness |

## Why this design

| Concern | Choice | Reason |
|---|---|---|
| Prices | integer ticks (`int64_t`) | exact comparisons; floating-point prices accumulate rounding error |
| Bid/ask levels | `std::map` with custom comparators | keeps levels sorted so the **best price is always `begin()`** |
| Orders at a price | `std::list` (FIFO queue) | preserves **time priority**; iterators stay valid for O(1) cancel |
| Cancel lookup | `std::unordered_map<OrderId, Location>` | jump straight to an order without scanning the book |
| Matching code | one **templated** routine for both sides | buy vs. sell differ only by the price comparator |

## Matching rules

1. **Price priority** — an incoming buy matches the *lowest* ask first (and vice versa).
2. **Time priority** — within one price level, the *earliest* resting order fills first.
3. Trades execute at the **resting** order's price.
4. Unfilled quantity rests only for a `GTC` limit order; `MARKET`/`IOC` discard it; `FOK` is all-or-nothing.

## Benchmark

Submitting 1,000,000 random orders (single thread, `-O3`, Apple Silicon; ~half cross and trade):

```
throughput     : 6.45 M orders/sec
latency  p50   :   125 ns
latency  p90   :   291 ns
latency  p99   :   583 ns
latency  p99.9 :  1208 ns
```

> Numbers vary by machine. The occasional multi-microsecond outlier comes from
> `std::map`/`std::list` node allocation — which is exactly what the memory-pool
> item on the roadmap targets. Reproduce with `./build/benchmark 1000000`.

## Market making (Avellaneda–Stoikov)

A market maker earns the spread but takes on **inventory risk**. The
[Avellaneda-Stoikov model](include/orderbook/MarketMaker.h) solves for the optimal
quotes: it skews around a *reservation price* that leans away from your inventory,
and sets a spread that scales with volatility, risk aversion, and time remaining.
`market_maker` runs a Monte Carlo comparison against a naive fixed-spread maker:

```
Maker                  | mean PnL | PnL std | inv RMS | max |inv| | PnL/inv-risk
Avellaneda-Stoikov     |    62.49 |    7.20 |    1.58 |       13  | 39.67
Symmetric (naive)      |    64.95 |   14.23 |    6.00 |       32  | 10.83
```

Same spread PnL, but A-S holds **~4× less inventory** and has **half the PnL
variance** — a 3.7× better risk-adjusted result. Inventory control is the point.

## Build & run

```bash
cmake -S . -B build
cmake --build build

./build/demo               # walk-through of every order type (src/main.cpp)
./build/benchmark 1000000  # latency + throughput report
./build/market_maker       # Avellaneda-Stoikov vs naive market-making sim
ctest --test-dir build     # 18 unit tests
```

Requires CMake ≥ 3.14 and a C++17 compiler. GoogleTest is fetched automatically.

## Project layout

```
include/orderbook/   Order.h, OrderBook.h, MarketMaker.h   (API + matcher + A-S)
src/                 OrderBook.cpp, main.cpp, market_maker_sim.cpp
bench/               benchmark.cpp
tests/               test_orderbook.cpp, test_market_maker.cpp   (GoogleTest)
```

## Roadmap

- [ ] Memory-pool allocator for order nodes (kill hot-path `new`/`delete`, cut tail latency)
- [ ] Replace `std::map` with an array of price buckets and measure the speedup
- [ ] Replay real market data (NASDAQ ITCH / LOBSTER sample feed)
- [ ] Single-producer lock-free ingress queue
