// Latency & throughput benchmark for the matching engine.
//
// We submit a large stream of random orders around a mid price (so roughly half
// cross and trade, half rest) and measure the wall-clock cost of EACH submit()
// call. Per-order latencies are collected, sorted, and reported as percentiles
// — the numbers a low-latency desk actually cares about (tail latency, not mean).

#include "orderbook/OrderBook.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <random>
#include <vector>

using namespace ob;
using Clock = std::chrono::steady_clock;

int main(int argc, char** argv) {
    const std::size_t N = (argc > 1) ? std::strtoull(argv[1], nullptr, 10) : 1'000'000;

    std::mt19937_64                    rng(12345);           // fixed seed = reproducible
    std::bernoulli_distribution        isBuy(0.5);
    std::normal_distribution<double>   priceTicks(10'000.0, 40.0);  // cluster around 10000
    std::uniform_int_distribution<int> qty(1, 100);

    OrderBook book;
    std::vector<double> latenciesNs;
    latenciesNs.reserve(N);

    for (std::size_t i = 0; i < N; ++i) {
        const OrderId  id = static_cast<OrderId>(i + 1);
        const Side     s  = isBuy(rng) ? Side::Buy : Side::Sell;
        const Price    p  = static_cast<Price>(std::llround(priceTicks(rng)));
        const Quantity q  = static_cast<Quantity>(qty(rng));

        const auto t0 = Clock::now();
        book.addLimitOrder(id, s, p, q);            // <-- the only thing we time
        const auto t1 = Clock::now();

        latenciesNs.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count());
    }

    std::sort(latenciesNs.begin(), latenciesNs.end());
    const auto pct = [&](double p) {
        return latenciesNs[static_cast<std::size_t>(p * (latenciesNs.size() - 1))];
    };
    const double totalSeconds = std::accumulate(latenciesNs.begin(), latenciesNs.end(), 0.0) / 1e9;

    std::printf("orders submitted : %zu\n",              N);
    std::printf("throughput       : %.2f M orders/sec\n", N / totalSeconds / 1e6);
    std::printf("latency  p50     : %6.0f ns\n",         pct(0.50));
    std::printf("latency  p90     : %6.0f ns\n",         pct(0.90));
    std::printf("latency  p99     : %6.0f ns\n",         pct(0.99));
    std::printf("latency  p99.9   : %6.0f ns\n",         pct(0.999));
    std::printf("latency  max     : %6.0f ns\n",         latenciesNs.back());
    std::printf("resting orders   : %zu\n",              book.numOrders());
    return 0;
}
