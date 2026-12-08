/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-09-23
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "hft/rng.hpp"

using hft::Rng;

template <typename T>
void shuffle(std::vector<T>& v, Rng& g) {
    for (std::size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[g.below(i)]);
}

template <typename T>
class Reservoir {
    std::vector<T> sample_;
    std::size_t k_, seen_ = 0;

public:
    explicit Reservoir(std::size_t k) : k_(k) { sample_.reserve(k); }
    void offer(const T& item, Rng& g) {
        ++seen_;
        if (sample_.size() < k_) {
            sample_.push_back(item);
        } else {
            const std::uint64_t j = g.below(seen_);
            if (j < k_) sample_[j] = item;
        }
    }
    const std::vector<T>& sample() const noexcept { return sample_; }
};

int rand5(Rng& g) { return static_cast<int>(g.below(5)) + 1; }
int rand7(Rng& g) {
    for (;;) {
        const int v = 5 * (rand5(g) - 1) + (rand5(g) - 1);
        if (v < 21) return v % 7 + 1;
    }
}

bool fair_from_biased(Rng& g, double p) {
    for (;;) {
        const bool a = g.coin(p), b = g.coin(p);
        if (a != b) return a;
    }
}

double exponential(Rng& g, double rate) { return -std::log(1.0 - g.uniform()) / rate; }

struct Point { double x, y; };
Point point_in_disc(Rng& g) {
    const double r = std::sqrt(g.uniform()), theta = 2.0 * std::numbers::pi * g.uniform();
    return {r * std::cos(theta), r * std::sin(theta)};
}

class WeightedSampler {
    std::vector<double> prefix_;

public:
    explicit WeightedSampler(const std::vector<double>& weights) {
        double sum = 0.0;
        for (double w : weights) prefix_.push_back(sum += w);
    }
    std::size_t operator()(Rng& g) const {
        const double u = g.uniform() * prefix_.back();
        return static_cast<std::size_t>(std::upper_bound(prefix_.begin(), prefix_.end(), u) - prefix_.begin());
    }
};

template <typename Counts>
double max_rel_error(const Counts& counts, double expected) {
    double worst = 0.0;
    for (auto c : counts) worst = std::max(worst, std::fabs(double(c) - expected) / expected);
    return worst;
}

int main() {
    Rng g(20250727);
    hft::Checker check;
    constexpr int kTrials = 1'200'000;

    std::array<int, 256> perm_count{};
    for (int t = 0; t < kTrials; ++t) {
        std::vector<int> v{0, 1, 2, 3};
        shuffle(v, g);
        ++perm_count[static_cast<std::size_t>(v[0] | v[1] << 2 | v[2] << 4 | v[3] << 6)];
    }
    std::vector<int> seen_perms;
    for (int c : perm_count) if (c) seen_perms.push_back(c);
    std::printf("1. Fisher-Yates\n");
    check.is_true("all 24 permutations of 4 items occur", seen_perms.size() == 24);
    check.near("max deviation from 1/24", max_rel_error(seen_perms, kTrials / 24.0), 0.0, 0.02);

    std::array<int, 20> picked{};
    for (int t = 0; t < kTrials / 4; ++t) {
        Reservoir<int> r(3);
        for (int item = 0; item < 20; ++item) r.offer(item, g);
        for (int item : r.sample()) ++picked[static_cast<std::size_t>(item)];
    }
    std::printf("2. reservoir sampling, k = 3 of 20\n");
    check.near("max deviation from 3/20", max_rel_error(picked, kTrials / 4 * 3.0 / 20.0), 0.0, 0.02);

    std::array<int, 7> sevens{};
    for (int t = 0; t < kTrials; ++t) ++sevens[static_cast<std::size_t>(rand7(g) - 1)];
    std::printf("3. rand7 from rand5\n");
    check.near("max deviation from 1/7", max_rel_error(sevens, kTrials / 7.0), 0.0, 0.01);

    int heads = 0;
    for (int t = 0; t < kTrials; ++t) heads += fair_from_biased(g, 0.9);
    std::printf("4. fair coin from a coin with p = 0.9\n");
    check.near("P(heads)", double(heads) / kTrials, 0.5, 0.002);

    double sum = 0, sumsq = 0;
    int tail = 0;
    for (int t = 0; t < kTrials; ++t) {
        const double x = exponential(g, 4.0);
        sum += x; sumsq += x * x; tail += x > 0.5;
    }
    const double mean = sum / kTrials;
    std::printf("5. exponential(rate = 4) by inverse transform\n");
    check.near("mean = 1/rate", mean, 0.25, 0.001);
    check.near("variance = 1/rate^2", sumsq / kTrials - mean * mean, 0.0625, 0.001);
    check.near("P(X > 0.5) = e^-2", double(tail) / kTrials, std::exp(-2.0), 0.001);

    double r_right = 0, r_wrong = 0;
    int inner_half = 0;
    for (int t = 0; t < kTrials; ++t) {
        const Point p = point_in_disc(g);
        const double r = std::hypot(p.x, p.y);
        r_right += r;
        inner_half += r < 0.5;
        r_wrong += g.uniform();
    }
    std::printf("6. uniform point in the unit disc\n");
    check.near("E[radius] with r = sqrt(U)", r_right / kTrials, 2.0 / 3.0, 0.001);
    check.near("P(radius < 1/2) = area ratio 1/4", double(inner_half) / kTrials, 0.25, 0.002);
    std::printf("  %-46s got %-14.8g (not uniform: too many points near the centre)\n",
                "E[radius] with r = U", r_wrong / kTrials);

    const WeightedSampler sampler({1, 2, 3, 4});
    std::array<int, 4> wc{};
    for (int t = 0; t < kTrials; ++t) ++wc[sampler(g)];
    std::printf("7. weighted sampling, weights 1:2:3:4\n");
    check.near("P(index 0) = 0.1", double(wc[0]) / kTrials, 0.1, 0.002);
    check.near("P(index 3) = 0.4", double(wc[3]) / kTrials, 0.4, 0.002);

    double s1 = 0, s2 = 0, s4 = 0;
    int within = 0;
    for (int t = 0; t < kTrials; ++t) {
        const double z = g.normal();
        s1 += z; s2 += z * z; s4 += z * z * z * z; within += std::fabs(z) < 1.96;
    }
    std::printf("8. normal samples (Box-Muller)\n");
    check.near("mean", s1 / kTrials, 0.0, 0.004);
    check.near("variance", s2 / kTrials, 1.0, 0.006);
    check.near("kurtosis E[Z^4] = 3", s4 / kTrials, 3.0, 0.04);
    check.near("P(|Z| < 1.96)", double(within) / kTrials, 0.95, 0.001);

    return check.exit_code();
}
