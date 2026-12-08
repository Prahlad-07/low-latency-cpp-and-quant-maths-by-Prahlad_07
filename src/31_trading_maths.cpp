/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-10-03
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "hft/rng.hpp"

struct TopOfBook {
    double bid, ask;
    double bid_qty, ask_qty;
};
inline double mid(const TopOfBook& b) noexcept { return 0.5 * (b.bid + b.ask); }
inline double spread(const TopOfBook& b) noexcept { return b.ask - b.bid; }

inline double microprice(const TopOfBook& b) noexcept {
    return (b.bid * b.ask_qty + b.ask * b.bid_qty) / (b.bid_qty + b.ask_qty);
}
inline double imbalance(const TopOfBook& b) noexcept {
    return (b.bid_qty - b.ask_qty) / (b.bid_qty + b.ask_qty);
}

class Vwap {
    double notional_ = 0.0, volume_ = 0.0;

public:
    void on_trade(double price, double qty) noexcept { notional_ += price * qty; volume_ += qty; }
    double value() const noexcept { return volume_ > 0 ? notional_ / volume_ : 0.0; }
};

class PositionTracker {
    std::int64_t position_ = 0;
    double avg_price_ = 0.0;
    double realised_ = 0.0;

public:
    void on_fill(std::int64_t signed_qty, double price) noexcept {
        if (position_ == 0 || (position_ > 0) == (signed_qty > 0)) {
            const double total = avg_price_ * static_cast<double>(std::llabs(position_)) +
                                 price * static_cast<double>(std::llabs(signed_qty));
            position_ += signed_qty;
            avg_price_ = total / static_cast<double>(std::llabs(position_));
            return;
        }
        const std::int64_t closing = std::min<std::int64_t>(std::llabs(signed_qty), std::llabs(position_));
        const double direction = position_ > 0 ? 1.0 : -1.0;
        realised_ += static_cast<double>(closing) * (price - avg_price_) * direction;
        position_ += signed_qty;
        if (position_ == 0) avg_price_ = 0.0;
        else if ((position_ > 0) != (direction > 0)) avg_price_ = price;
    }
    std::int64_t position() const noexcept { return position_; }
    double avg_price() const noexcept { return avg_price_; }
    double realised() const noexcept { return realised_; }
    double unrealised(double mark) const noexcept { return static_cast<double>(position_) * (mark - avg_price_); }
};

inline std::vector<double> log_returns(const std::vector<double>& prices) {
    std::vector<double> r;
    for (std::size_t i = 1; i < prices.size(); ++i) r.push_back(std::log(prices[i] / prices[i - 1]));
    return r;
}
inline double mean_of(const std::vector<double>& v) noexcept {
    double s = 0.0;
    for (double x : v) s += x;
    return s / static_cast<double>(v.size());
}
inline double stddev_of(const std::vector<double>& v) noexcept {
    const double m = mean_of(v);
    double s = 0.0;
    for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / static_cast<double>(v.size() - 1));
}
inline double realised_vol(const std::vector<double>& prices, double periods_per_year) {
    return stddev_of(log_returns(prices)) * std::sqrt(periods_per_year);
}

inline double sharpe(const std::vector<double>& returns, double periods_per_year, double rf_per_period = 0.0) {
    return (mean_of(returns) - rf_per_period) / stddev_of(returns) * std::sqrt(periods_per_year);
}
inline double max_drawdown(const std::vector<double>& equity) noexcept {
    double peak = equity.front(), worst = 0.0;
    for (double e : equity) {
        peak = std::max(peak, e);
        worst = std::max(worst, (peak - e) / peak);
    }
    return worst;
}

inline double kelly_fraction(double p, double b) noexcept { return p - (1.0 - p) / b; }
inline double log_growth(double f, double p, double b) noexcept {
    return p * std::log(1.0 + b * f) + (1.0 - p) * std::log(1.0 - f);
}
inline double kelly_leverage(double mu, double sigma) noexcept { return mu / (sigma * sigma); }

inline double simulated_growth(hft::Rng& g, double f, double p, double b, int bets) {
    double log_wealth = 0.0;
    for (int i = 0; i < bets; ++i) log_wealth += std::log(g.coin(p) ? 1.0 + b * f : 1.0 - f);
    return log_wealth / bets;
}

inline double mm_edge_per_fill(double half_spread, double informed, double adverse_move) noexcept {
    return half_spread - informed * adverse_move;
}

int main() {
    hft::Checker check;
    hft::Rng g(20250810);

    std::printf("1. top of book: bid 100.00 x 900, ask 100.02 x 100\n");
    const TopOfBook book{100.00, 100.02, 900, 100};
    check.near("mid", mid(book), 100.01, 1e-12);
    check.near("spread", spread(book), 0.02, 1e-12);
    check.near("microprice (pulled toward the ask)", microprice(book), 100.018, 1e-9);
    check.near("imbalance", imbalance(book), 0.8, 1e-12);

    std::printf("2. VWAP\n");
    Vwap vwap;
    vwap.on_trade(100.0, 200);
    vwap.on_trade(101.0, 300);
    vwap.on_trade(99.0, 500);
    check.near("VWAP of 200@100, 300@101, 500@99", vwap.value(), 99.8, 1e-12);

    std::printf("3. position and PnL\n");
    PositionTracker pos;
    pos.on_fill(+100, 10.0);
    pos.on_fill(+100, 12.0);
    check.near("avg price after buying 100@10, 100@12", pos.avg_price(), 11.0, 1e-12);
    pos.on_fill(-150, 13.0);
    check.near("realised after selling 150@13", pos.realised(), 300.0, 1e-9);
    check.near("unrealised on remaining 50, mark 13", pos.unrealised(13.0), 100.0, 1e-9);
    pos.on_fill(-100, 9.0);
    check.is_true("position flipped to -50", pos.position() == -50);
    check.near("realised after the flip", pos.realised(), 200.0, 1e-9);
    check.near("avg price of the new short", pos.avg_price(), 9.0, 1e-12);
    check.near("unrealised short 50, mark 8", pos.unrealised(8.0), 50.0, 1e-9);
    pos.on_fill(+50, 8.0);
    check.near("flat: total realised", pos.realised(), 250.0, 1e-9);

    std::printf("4. realised volatility: simulate daily prices with 20%% annual vol\n");
    std::vector<double> prices{100.0};
    const double daily_vol = 0.20 / std::sqrt(252.0);
    for (int d = 0; d < 100'000; ++d) prices.push_back(prices.back() * std::exp(daily_vol * g.normal()));
    check.near("annualised realised vol", realised_vol(prices, 252.0), 0.20, 0.003);

    std::printf("5. Sharpe and drawdown\n");
    std::vector<double> rets;
    for (int d = 0; d < 200'000; ++d) rets.push_back(0.0008 + 0.01 * g.normal());
    check.near("Sharpe = 0.0008 / 0.01 * sqrt(252)", sharpe(rets, 252.0), 0.08 * std::sqrt(252.0), 0.08);
    check.near("max drawdown of {100,120,90,110,80,130}", max_drawdown({100, 120, 90, 110, 80, 130}), 1.0 / 3.0, 1e-12);

    std::printf("6. Kelly: 60%% win probability at even odds\n");
    const double f_star = kelly_fraction(0.6, 1.0);
    check.near("Kelly fraction", f_star, 0.2, 1e-12);
    check.near("growth at f = 0.2 (simulated)", simulated_growth(g, 0.2, 0.6, 1.0, 2'000'000), log_growth(0.2, 0.6, 1.0), 0.001);
    check.is_true("Kelly beats half-Kelly and double-Kelly",
                  log_growth(0.2, 0.6, 1.0) > log_growth(0.1, 0.6, 1.0) && log_growth(0.2, 0.6, 1.0) > log_growth(0.4, 0.6, 1.0));
    check.is_true("over-betting (f = 0.45) has NEGATIVE growth", log_growth(0.45, 0.6, 1.0) < 0.0);
    std::printf("  growth per bet: f=0.1 %.4f | f=0.2 %.4f | f=0.4 %.4f | f=0.45 %.4f\n", log_growth(0.1, 0.6, 1.0),
                log_growth(0.2, 0.6, 1.0), log_growth(0.4, 0.6, 1.0), log_growth(0.45, 0.6, 1.0));
    check.near("continuous Kelly leverage, mu 8%, sigma 20%", kelly_leverage(0.08, 0.20), 2.0, 1e-12);

    std::printf("7. market-making edge\n");
    check.near("half-spread 1.0, 20% informed, move 3.0", mm_edge_per_fill(1.0, 0.2, 3.0), 0.4, 1e-12);
    check.near("break-even half-spread at 40% informed", mm_edge_per_fill(1.2, 0.4, 3.0), 0.0, 1e-12);

    return check.exit_code();
}
