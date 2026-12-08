/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-09-14
 */
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "hft/rng.hpp"

inline double norm_pdf(double x) noexcept { return std::exp(-0.5 * x * x) / std::sqrt(2.0 * std::numbers::pi); }
inline double norm_cdf(double x) noexcept { return 0.5 * std::erfc(-x / std::numbers::sqrt2); }

struct Option {
    double S;
    double K;
    double r;
    double sigma;
    double T;
};

struct D { double d1, d2; };
inline D d12(const Option& o) noexcept {
    const double vol_sqrt_t = o.sigma * std::sqrt(o.T);
    const double d1 = (std::log(o.S / o.K) + (o.r + 0.5 * o.sigma * o.sigma) * o.T) / vol_sqrt_t;
    return {d1, d1 - vol_sqrt_t};
}
inline double bs_call(const Option& o) noexcept {
    const auto [d1, d2] = d12(o);
    return o.S * norm_cdf(d1) - o.K * std::exp(-o.r * o.T) * norm_cdf(d2);
}
inline double bs_put(const Option& o) noexcept {
    const auto [d1, d2] = d12(o);
    return o.K * std::exp(-o.r * o.T) * norm_cdf(-d2) - o.S * norm_cdf(-d1);
}

struct Greeks {
    double delta;
    double gamma;
    double vega;
    double theta;
    double rho;
};
inline Greeks call_greeks(const Option& o) noexcept {
    const auto [d1, d2] = d12(o);
    const double sqrt_t = std::sqrt(o.T), disc = std::exp(-o.r * o.T);
    return {
        norm_cdf(d1),
        norm_pdf(d1) / (o.S * o.sigma * sqrt_t),
        o.S * norm_pdf(d1) * sqrt_t,
        -o.S * norm_pdf(d1) * o.sigma / (2.0 * sqrt_t) - o.r * o.K * disc * norm_cdf(d2),
        o.K * o.T * disc * norm_cdf(d2),
    };
}

inline double implied_vol_call(Option o, double market_price, int* iterations = nullptr) noexcept {
    double lo = 1e-6, hi = 5.0;
    o.sigma = 0.2;
    int i = 0;
    for (; i < 100; ++i) {
        const double diff = bs_call(o) - market_price;
        if (std::fabs(diff) < 1e-12) break;
        if (diff > 0) hi = o.sigma; else lo = o.sigma;
        const double vega = call_greeks(o).vega;
        double next = vega > 1e-12 ? o.sigma - diff / vega : -1.0;
        if (next <= lo || next >= hi) next = 0.5 * (lo + hi);
        o.sigma = next;
    }
    if (iterations) *iterations = i;
    return o.sigma;
}

struct McResult { double price, std_error; };
inline McResult mc_call(const Option& o, int pairs, hft::Rng& g) noexcept {
    const double drift = (o.r - 0.5 * o.sigma * o.sigma) * o.T;
    const double vol = o.sigma * std::sqrt(o.T);
    const double disc = std::exp(-o.r * o.T);
    double sum = 0.0, sumsq = 0.0;
    for (int i = 0; i < pairs; ++i) {
        const double z = g.normal();
        const double up = std::max(o.S * std::exp(drift + vol * z) - o.K, 0.0);
        const double down = std::max(o.S * std::exp(drift - vol * z) - o.K, 0.0);
        const double payoff = 0.5 * (up + down) * disc;
        sum += payoff;
        sumsq += payoff * payoff;
    }
    const double mean = sum / pairs;
    const double var = sumsq / pairs - mean * mean;
    return {mean, std::sqrt(var / pairs)};
}

inline double binomial(const Option& o, int steps, bool is_call, bool american) {
    const double dt = o.T / steps;
    const double u = std::exp(o.sigma * std::sqrt(dt)), d = 1.0 / u;
    const double disc = std::exp(-o.r * dt);
    const double p = (std::exp(o.r * dt) - d) / (u - d);
    auto payoff = [&](double s) { return is_call ? std::max(s - o.K, 0.0) : std::max(o.K - s, 0.0); };

    std::vector<double> v(static_cast<std::size_t>(steps) + 1);
    for (int j = 0; j <= steps; ++j)
        v[static_cast<std::size_t>(j)] = payoff(o.S * std::pow(u, j) * std::pow(d, steps - j));

    for (int step = steps - 1; step >= 0; --step) {
        for (int j = 0; j <= step; ++j) {
            const auto k = static_cast<std::size_t>(j);
            double value = disc * (p * v[k + 1] + (1.0 - p) * v[k]);
            if (american) value = std::max(value, payoff(o.S * std::pow(u, j) * std::pow(d, step - j)));
            v[k] = value;
        }
    }
    return v[0];
}

int main() {
    hft::Checker check;
    const Option o{100.0, 100.0, 0.05, 0.20, 1.0};

    std::printf("1. Black-Scholes, S=100 K=100 r=5%% sigma=20%% T=1\n");
    const double call = bs_call(o), put = bs_put(o);
    check.near("call", call, 10.450584, 1e-5);
    check.near("put", put, 5.573526, 1e-5);

    std::printf("2. Greeks: analytic vs finite difference\n");
    const Greeks gk = call_greeks(o);
    auto bump = [&](double Option::* field, double h) {
        Option up = o, down = o;
        up.*field += h;
        down.*field -= h;
        return (bs_call(up) - bs_call(down)) / (2 * h);
    };
    Option su = o, sd = o;
    su.S += 0.01;
    sd.S -= 0.01;
    check.near("delta", gk.delta, bump(&Option::S, 1e-4), 1e-7);
    check.near("gamma", gk.gamma, (bs_call(su) - 2 * call + bs_call(sd)) / 1e-4, 1e-6);
    check.near("vega", gk.vega, bump(&Option::sigma, 1e-5), 1e-5);
    check.near("theta (= -dC/dT)", gk.theta, -bump(&Option::T, 1e-5), 1e-5);
    check.near("rho", gk.rho, bump(&Option::r, 1e-5), 1e-5);
    check.near("put delta = call delta - 1", gk.delta - 1.0, -norm_cdf(-d12(o).d1), 1e-14);

    std::printf("3. put-call parity\n");
    check.near("C - P = S - K e^(-rT)", call - put, o.S - o.K * std::exp(-o.r * o.T), 1e-12);

    std::printf("4. implied volatility\n");
    int iters = 0;
    Option unknown = o;
    unknown.sigma = 0.37;
    check.near("recover sigma = 0.37 from its price", implied_vol_call(o, bs_call(unknown), &iters), 0.37, 1e-9);
    std::printf("  Newton iterations: %d\n", iters);
    Option deep = o;
    deep.K = 180;
    deep.sigma = 0.15;
    check.near("deep OTM, sigma = 0.15", implied_vol_call(deep, bs_call(deep)), 0.15, 1e-6);

    std::printf("5. Monte Carlo, 500k antithetic pairs\n");
    hft::Rng g(20250713);
    const McResult mc = mc_call(o, 500'000, g);
    check.near("MC call price (tolerance = 4 std errors)", mc.price, call, 4 * mc.std_error);
    std::printf("  standard error %.5f -> 95%% interval [%.4f, %.4f]\n", mc.std_error,
                mc.price - 1.96 * mc.std_error, mc.price + 1.96 * mc.std_error);

    std::printf("6. binomial tree\n");
    check.near("European call, 2000 steps -> Black-Scholes", binomial(o, 2000, true, false), call, 2e-3);
    check.near("European put, 2000 steps -> Black-Scholes", binomial(o, 2000, false, false), put, 2e-3);
    const double am_put = binomial(o, 2000, false, true);
    check.near("American put (early exercise premium)", am_put, 6.0904, 2e-3);
    check.is_true("American put > European put", am_put > put + 0.4);
    check.near("American call = European call (no dividends)", binomial(o, 2000, true, true), binomial(o, 2000, true, false), 1e-9);

    return check.exit_code();
}
