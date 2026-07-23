#pragma once

#include <algorithm>
#include <cmath>

namespace ob {

// A bid/ask quote pair plus the reservation price it was centred on.
struct Quotes {
    double bid;
    double ask;
    double reservationPrice;
};

// Avellaneda-Stoikov (2008) optimal market making.
//
// A market maker earns the spread but takes on inventory risk: if the price
// drifts while you're holding a big position, you lose. A-S solves for the quotes
// that maximise terminal wealth under that risk by doing two things:
//
//   1) Skewing quotes around a RESERVATION PRICE that leans away from your
//      inventory — long inventory -> quote lower to sell it off, and vice versa.
//        r = s - q * gamma * sigma^2 * (T - t)
//   2) Setting an OPTIMAL SPREAD that widens with risk aversion, volatility, and
//      time remaining, and tightens with order-flow intensity kappa.
//        delta = gamma * sigma^2 * (T - t) + (2/gamma) * ln(1 + gamma/kappa)
class AvellanedaStoikov {
public:
    AvellanedaStoikov(double gamma, double sigma, double kappa, double horizon)
        : gamma_(gamma), sigma_(sigma), kappa_(kappa), T_(horizon) {}

    Quotes quote(double mid, double inventory, double t) const {
        const double tau         = std::max(T_ - t, 0.0);
        const double reservation = mid - inventory * gamma_ * sigma_ * sigma_ * tau;
        const double spread      = gamma_ * sigma_ * sigma_ * tau
                                 + (2.0 / gamma_) * std::log(1.0 + gamma_ / kappa_);
        return Quotes{reservation - spread / 2.0, reservation + spread / 2.0, reservation};
    }

    // The inventory-independent spread floor (the value at t = T).
    double terminalSpread() const { return (2.0 / gamma_) * std::log(1.0 + gamma_ / kappa_); }

private:
    double gamma_, sigma_, kappa_, T_;
};

// Naive benchmark: a fixed half-spread centred on the mid, blind to inventory.
// It earns the same spread but lets inventory (and therefore risk) run away.
class SymmetricMaker {
public:
    explicit SymmetricMaker(double halfSpread) : half_(halfSpread) {}

    Quotes quote(double mid, double /*inventory*/, double /*t*/) const {
        return Quotes{mid - half_, mid + half_, mid};
    }

private:
    double half_;
};

} // namespace ob
