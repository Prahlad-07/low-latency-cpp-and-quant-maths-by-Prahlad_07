/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-08-29
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <queue>
#include <vector>

#include "hft/rng.hpp"

class RunningStats {
    std::uint64_t n_ = 0;
    double mean_ = 0.0, m2_ = 0.0;

public:
    void add(double x) noexcept {
        ++n_;
        const double delta = x - mean_;
        mean_ += delta / static_cast<double>(n_);
        m2_ += delta * (x - mean_);
    }
    std::uint64_t count() const noexcept { return n_; }
    double mean() const noexcept { return mean_; }
    double variance() const noexcept { return n_ > 1 ? m2_ / static_cast<double>(n_ - 1) : 0.0; }
    double stddev() const noexcept { return std::sqrt(variance()); }
};

class Ewma {
    double alpha_, mean_ = 0.0, var_ = 0.0;
    bool started_ = false;

public:
    explicit Ewma(double alpha) noexcept : alpha_(alpha) {}
    static Ewma from_half_life(double h) noexcept { return Ewma(1.0 - std::exp2(-1.0 / h)); }

    void add(double x) noexcept {
        if (!started_) { mean_ = x; started_ = true; return; }
        const double delta = x - mean_;
        mean_ += alpha_ * delta;
        var_ = (1.0 - alpha_) * (var_ + alpha_ * delta * delta);
    }
    double mean() const noexcept { return mean_; }
    double variance() const noexcept { return var_; }
    double alpha() const noexcept { return alpha_; }
};

class OnlineRegression {
    std::uint64_t n_ = 0;
    double mx_ = 0.0, my_ = 0.0, sxx_ = 0.0, syy_ = 0.0, sxy_ = 0.0;

public:
    void add(double x, double y) noexcept {
        ++n_;
        const double dx = x - mx_, dy = y - my_;
        mx_ += dx / static_cast<double>(n_);
        my_ += dy / static_cast<double>(n_);
        sxx_ += dx * (x - mx_);
        syy_ += dy * (y - my_);
        sxy_ += dx * (y - my_);
    }
    double beta() const noexcept { return sxy_ / sxx_; }
    double alpha() const noexcept { return my_ - beta() * mx_; }
    double correlation() const noexcept { return sxy_ / std::sqrt(sxx_ * syy_); }
    double r_squared() const noexcept { const double c = correlation(); return c * c; }
    double covariance() const noexcept { return sxy_ / static_cast<double>(n_ - 1); }
};

template <std::size_t N>
class RollingWindow {
    double buf_[N] = {};
    std::size_t head_ = 0, count_ = 0;
    double sum_ = 0.0, sumsq_ = 0.0;

public:
    void add(double x) noexcept {
        if (count_ == N) {
            const double old = buf_[head_];
            sum_ -= old;
            sumsq_ -= old * old;
        } else {
            ++count_;
        }
        buf_[head_] = x;
        head_ = (head_ + 1) % N;
        sum_ += x;
        sumsq_ += x * x;
    }
    bool full() const noexcept { return count_ == N; }
    double mean() const noexcept { return sum_ / static_cast<double>(count_); }
    double variance() const noexcept {
        const double m = mean();
        return std::max(0.0, sumsq_ / static_cast<double>(count_) - m * m);
    }
};

std::vector<int> sliding_max(const std::vector<int>& v, std::size_t window) {
    std::vector<int> out;
    std::deque<std::size_t> dq;
    for (std::size_t i = 0; i < v.size(); ++i) {
        while (!dq.empty() && v[dq.back()] <= v[i]) dq.pop_back();
        dq.push_back(i);
        if (dq.front() + window <= i) dq.pop_front();
        if (i + 1 >= window) out.push_back(v[dq.front()]);
    }
    return out;
}

class RunningMedian {
    std::priority_queue<double> low_;
    std::priority_queue<double, std::vector<double>, std::greater<>> high_;

public:
    void add(double x) {
        if (low_.empty() || x <= low_.top()) low_.push(x); else high_.push(x);
        if (low_.size() > high_.size() + 1) { high_.push(low_.top()); low_.pop(); }
        else if (high_.size() > low_.size()) { low_.push(high_.top()); high_.pop(); }
    }
    double median() const {
        return low_.size() > high_.size() ? low_.top() : 0.5 * (low_.top() + high_.top());
    }
};

double kahan_sum(const std::vector<double>& v) noexcept {
    double sum = 0.0, c = 0.0;
    for (double x : v) {
        const double y = x - c;
        const double t = sum + y;
        c = (t - sum) - y;
        sum = t;
    }
    return sum;
}

int main() {
    hft::Rng g(20250629);
    hft::Checker check;

    RunningStats rs;
    double naive_sum = 0.0, naive_sumsq = 0.0;
    constexpr int kN = 1'000'000;
    for (int i = 0; i < kN; ++i) {
        const double x = 1e9 + 2.0 * g.normal();
        rs.add(x);
        naive_sum += x;
        naive_sumsq += x * x;
    }
    const double naive_var = naive_sumsq / kN - (naive_sum / kN) * (naive_sum / kN);
    std::printf("1. Welford vs naive variance, data ~ N(1e9, 2^2)\n");
    check.near("Welford variance", rs.variance(), 4.0, 0.03);
    std::printf("  %-46s got %-14.8g (catastrophic cancellation)\n", "naive E[x^2]-E[x]^2", naive_var);

    std::printf("2. EWMA\n");
    Ewma ew = Ewma::from_half_life(10.0);
    check.near("alpha for half-life 10", ew.alpha(), 0.0669670084, 1e-9);
    for (int i = 0; i < 5000; ++i) ew.add(50.0 + 3.0 * g.normal());
    check.near("EWMA mean of N(50, 3^2)", ew.mean(), 50.0, 2.0);
    check.near("EWMA variance of N(50, 3^2)", ew.variance(), 9.0, 4.5);

    std::printf("3. online regression, true model y = 1.5 + 0.8 x + N(0, 0.5^2)\n");
    OnlineRegression reg;
    for (int i = 0; i < 200'000; ++i) {
        const double x = g.normal();
        reg.add(x, 1.5 + 0.8 * x + 0.5 * g.normal());
    }
    check.near("beta", reg.beta(), 0.8, 0.01);
    check.near("alpha", reg.alpha(), 1.5, 0.01);
    check.near("R^2 = 0.64 / (0.64 + 0.25)", reg.r_squared(), 0.64 / 0.89, 0.01);

    std::printf("4. rolling window (64)\n");
    RollingWindow<64> win;
    std::vector<double> hist;
    for (int i = 0; i < 1000; ++i) { hist.push_back(g.uniform(90, 110)); win.add(hist.back()); }
    double m = 0.0, v = 0.0;
    for (std::size_t i = hist.size() - 64; i < hist.size(); ++i) m += hist[i] / 64.0;
    for (std::size_t i = hist.size() - 64; i < hist.size(); ++i) v += (hist[i] - m) * (hist[i] - m) / 64.0;
    check.near("rolling mean", win.mean(), m, 1e-9);
    check.near("rolling variance", win.variance(), v, 1e-7);

    std::printf("5. sliding window maximum\n");
    std::vector<int> data(5000);
    for (int& x : data) x = static_cast<int>(g.below(1000));
    const auto fast = sliding_max(data, 50);
    bool same = fast.size() == data.size() - 49;
    for (std::size_t i = 0; same && i < fast.size(); ++i)
        same = fast[i] == *std::max_element(data.begin() + static_cast<long>(i), data.begin() + static_cast<long>(i) + 50);
    check.is_true("monotonic deque == brute force", same);
    check.is_true("example {1,3,-1,-3,5,3,6,7}, k=3 -> {3,3,5,5,6,7}",
                  sliding_max({1, 3, -1, -3, 5, 3, 6, 7}, 3) == std::vector<int>{3, 3, 5, 5, 6, 7});

    std::printf("6. running median\n");
    RunningMedian rm;
    std::vector<double> all;
    bool med_ok = true;
    for (int i = 0; i < 2001; ++i) {
        const double x = g.normal();
        rm.add(x);
        all.push_back(x);
        if (i % 200 == 0) {
            std::vector<double> s = all;
            std::sort(s.begin(), s.end());
            const double expected = s.size() % 2 ? s[s.size() / 2] : 0.5 * (s[s.size() / 2 - 1] + s[s.size() / 2]);
            med_ok = med_ok && std::fabs(rm.median() - expected) < 1e-12;
        }
    }
    check.is_true("two heaps == sort-based median", med_ok);

    std::printf("7. summing 0.1 ten million times\n");
    const std::vector<double> tenths(10'000'000, 0.1);
    double plain = 0.0;
    for (double x : tenths) plain += x;
    const double kahan = kahan_sum(tenths);
    std::printf("  %-46s error %.3e\n", "plain sum", std::fabs(plain - 1e6));
    std::printf("  %-46s error %.3e\n", "Kahan sum", std::fabs(kahan - 1e6));
    check.is_true("Kahan error is far smaller", std::fabs(kahan - 1e6) < 1e-9 && std::fabs(plain - 1e6) > 1e-6);

    return check.exit_code();
}
