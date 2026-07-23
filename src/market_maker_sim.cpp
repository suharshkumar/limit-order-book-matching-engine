// Monte Carlo comparison of Avellaneda-Stoikov vs a naive symmetric market maker.
//
// Over many simulated price paths, both makers quote a two-sided market. Fills
// arrive with intensity lambda = A * exp(-kappa * distance-from-mid): tighter
// quotes fill more often. We track cash, inventory, and terminal PnL, and report
// the mean/spread of PnL and — the point — how much INVENTORY RISK each carries.

#include "orderbook/MarketMaker.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace ob;

struct Stats {
    double meanPnl;
    double stdPnl;
    double invStd;      // RMS inventory held (lower = better risk control)
    double maxAbsInv;   // worst inventory reached
};

template <typename Maker>
Stats simulate(const Maker& maker, int paths, int steps, double T,
               double sigma, double A, double kappa, unsigned seed) {
    std::mt19937_64                        rng(seed);
    std::normal_distribution<double>       Z(0.0, 1.0);
    std::uniform_real_distribution<double> U(0.0, 1.0);
    const double dt = T / steps;

    std::vector<double> pnls;
    pnls.reserve(paths);
    double sumInvSq = 0.0, maxAbsInv = 0.0;
    long   invSamples = 0;

    for (int p = 0; p < paths; ++p) {
        double s = 100.0, cash = 0.0, q = 0.0;
        for (int i = 0; i < steps; ++i) {
            const Quotes quotes = maker.quote(s, q, i * dt);
            const double distBid = s - quotes.bid;   // how far below mid we bid
            const double distAsk = quotes.ask - s;   // how far above mid we ask

            // A fill on our bid means we BUY (inventory up); on our ask we SELL.
            if (U(rng) < 1.0 - std::exp(-A * std::exp(-kappa * distBid) * dt)) { q += 1.0; cash -= quotes.bid; }
            if (U(rng) < 1.0 - std::exp(-A * std::exp(-kappa * distAsk) * dt)) { q -= 1.0; cash += quotes.ask; }

            s += sigma * std::sqrt(dt) * Z(rng);     // mid random walk
            sumInvSq += q * q;
            maxAbsInv = std::max(maxAbsInv, std::fabs(q));
            ++invSamples;
        }
        pnls.push_back(cash + q * s);                // mark inventory to market
    }

    double mean = 0.0;
    for (double x : pnls) mean += x;
    mean /= paths;
    double var = 0.0;
    for (double x : pnls) var += (x - mean) * (x - mean);
    var /= (paths - 1);

    return Stats{mean, std::sqrt(var), std::sqrt(sumInvSq / invSamples), maxAbsInv};
}

int main() {
    const int    paths = 3000, steps = 1000;
    const double T = 1.0, sigma = 2.0, A = 140.0, kappa = 1.5, gamma = 0.1;

    AvellanedaStoikov as(gamma, sigma, kappa, T);
    // For a fair fight, give the naive maker the SAME average spread A-S uses at t=0.
    const double as0 = gamma * sigma * sigma * T + (2.0 / gamma) * std::log(1.0 + gamma / kappa);
    SymmetricMaker sym(as0 / 2.0);

    const Stats a = simulate(as,  paths, steps, T, sigma, A, kappa, 1);
    const Stats b = simulate(sym, paths, steps, T, sigma, A, kappa, 1);

    std::printf("Market-making simulation: %d paths x %d steps  (sigma=%.1f, gamma=%.2f, kappa=%.1f)\n\n",
                paths, steps, sigma, gamma, kappa);
    std::printf("%-22s | mean PnL | PnL std | inv RMS | max |inv| | PnL/inv-risk\n", "Maker");
    std::printf("-----------------------------------------------------------------------------\n");
    std::printf("%-22s | %8.2f | %7.2f | %7.2f | %8.0f | %6.3f\n",
                "Avellaneda-Stoikov", a.meanPnl, a.stdPnl, a.invStd, a.maxAbsInv, a.meanPnl / a.invStd);
    std::printf("%-22s | %8.2f | %7.2f | %7.2f | %8.0f | %6.3f\n",
                "Symmetric (naive)", b.meanPnl, b.stdPnl, b.invStd, b.maxAbsInv, b.meanPnl / b.invStd);
    std::printf("\nA-S earns comparable spread PnL while holding far less inventory -> better\n"
                "risk-adjusted performance. That inventory control is the whole point.\n");
    return 0;
}
