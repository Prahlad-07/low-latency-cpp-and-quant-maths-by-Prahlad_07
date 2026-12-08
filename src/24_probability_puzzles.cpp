/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-08-26
 */


#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <numeric>

#include "hft/rng.hpp"
using hft::Rng;

double flips_until(Rng& g, bool first, bool second, int trials) {
    std::uint64_t total = 0;
    for (int t = 0; t < trials; ++t) {
        bool prev = g.coin(), cur = g.coin();
        int n = 2;
        while (!(prev == first && cur == second)) {
            prev = cur;
            cur = g.coin();
            ++n;
        }
        total += static_cast<std::uint64_t>(n);
    }
    return double(total) / trials;
}

double monty_hall_switch(Rng& g, int trials) {
    int wins = 0;
    for (int t = 0; t < trials; ++t) wins += g.below(3) != g.below(3);
    return double(wins) / trials;
}

double birthday_exact(int k) {
    double none = 1.0;
    for (int i = 0; i < k; ++i) none *= double(365 - i) / 365.0;
    return 1.0 - none;
}
double birthday_sim(Rng& g, int k, int trials) {
    int hits = 0;
    for (int t = 0; t < trials; ++t) {
        std::array<bool, 365> seen{};
        for (int i = 0; i < k; ++i) {
            const auto d = g.below(365);
            if (seen[d]) { ++hits; break; }
            seen[d] = true;
        }
    }
    return double(hits) / trials;
}

double coupon_exact(int n) {
    double h = 0.0;
    for (int i = 1; i <= n; ++i) h += 1.0 / i;
    return n * h;
}
double coupon_sim(Rng& g, int n, int trials) {
    std::uint64_t total = 0;
    for (int t = 0; t < trials; ++t) {
        std::uint64_t seen = 0;
        int distinct = 0;
        while (distinct < n) {
            const std::uint64_t bit = 1ull << g.below(static_cast<std::uint64_t>(n));
            if (!(seen & bit)) { seen |= bit; ++distinct; }
            ++total;
        }
    }
    return double(total) / trials;
}

double ruin_exact(int i, int N, double p) {
    if (p == 0.5) return double(i) / N;
    const double r = (1.0 - p) / p;
    return (1.0 - std::pow(r, i)) / (1.0 - std::pow(r, N));
}
double ruin_sim(Rng& g, int i, int N, double p, int trials) {
    int wins = 0;
    for (int t = 0; t < trials; ++t) {
        int x = i;
        while (x > 0 && x < N) x += g.coin(p) ? 1 : -1;
        wins += x == N;
    }
    return double(wins) / trials;
}

double broken_stick(Rng& g, int trials) {
    int ok = 0;
    for (int t = 0; t < trials; ++t) {
        double a = g.uniform(), b = g.uniform();
        if (a > b) std::swap(a, b);
        ok += std::max({a, b - a, 1.0 - b}) < 0.5;
    }
    return double(ok) / trials;
}

double max_two_dice(Rng& g, int trials) {
    std::uint64_t total = 0;
    for (int t = 0; t < trials; ++t) total += 1 + std::max(g.below(6), g.below(6));
    return double(total) / trials;
}

double reroll_game(Rng& g, int trials) {
    std::uint64_t total = 0;
    for (int t = 0; t < trials; ++t) {
        std::uint64_t roll = 1 + g.below(6);
        if (roll <= 3) roll = 1 + g.below(6);
        total += roll;
    }
    return double(total) / trials;
}

double uniforms_to_exceed_one(Rng& g, int trials) {
    std::uint64_t total = 0;
    for (int t = 0; t < trials; ++t) {
        double sum = 0.0;
        while (sum <= 1.0) { sum += g.uniform(); ++total; }
    }
    return double(total) / trials;
}

double walk_exit_time(Rng& g, int a, int trials) {
    std::uint64_t total = 0;
    for (int t = 0; t < trials; ++t) {
        int x = 0;
        while (x > -a && x < a) { x += g.coin() ? 1 : -1; ++total; }
    }
    return double(total) / trials;
}

double secretary_exact(int n, int r) {
    double s = 0.0;
    for (int i = r + 1; i <= n; ++i) s += 1.0 / (i - 1);
    return double(r) / n * s;
}

double secretary_sim(Rng& g, int n, int r, int trials) {
    std::array<int, 128> rank{};
    int wins = 0;
    for (int t = 0; t < trials; ++t) {
        std::iota(rank.begin(), rank.begin() + n, 0);
        std::shuffle(rank.begin(), rank.begin() + n, g);
        const int best_seen = *std::max_element(rank.begin(), rank.begin() + r);
        int chosen = -1;
        for (int i = r; i < n; ++i)
            if (rank[static_cast<std::size_t>(i)] > best_seen) { chosen = rank[static_cast<std::size_t>(i)]; break; }
        wins += chosen == n - 1;
    }
    return double(wins) / trials;
}

double bayes_exact(double prior, double sensitivity, double specificity) {
    const double true_pos = sensitivity * prior;
    const double false_pos = (1.0 - specificity) * (1.0 - prior);
    return true_pos / (true_pos + false_pos);
}

double bayes_sim(Rng& g, double prior, double sensitivity, double specificity, int trials) {
    int positives = 0, sick_and_positive = 0;
    for (int t = 0; t < trials; ++t) {
        const bool sick = g.coin(prior);
        const bool positive = sick ? g.coin(sensitivity) : g.coin(1.0 - specificity);
        positives += positive;
        sick_and_positive += sick && positive;
    }
    return double(sick_and_positive) / positives;
}

double two_children(Rng& g, int trials) {
    int at_least_one = 0, both = 0;
    for (int t = 0; t < trials; ++t) {
        const bool a = g.coin(), b = g.coin();
        at_least_one += a || b;
        both += a && b;
    }
    return double(both) / at_least_one;
}

double estimate_pi(Rng& g, int trials) {
    int inside = 0;
    for (int t = 0; t < trials; ++t) {
        const double x = g.uniform(), y = g.uniform();
        inside += x * x + y * y < 1.0;
    }
    return 4.0 * inside / trials;
}

int main() {
    Rng g(20250622);
    hft::Checker check;
    constexpr int kN = 2'000'000;

    std::printf("probability puzzles: simulation vs closed form\n");
    check.near("1. E[flips until HH]", flips_until(g, true, true, kN), 6.0, 0.02);
    check.near("   E[flips until HT]", flips_until(g, true, false, kN), 4.0, 0.02);
    check.near("2. Monty Hall, P(win | switch)", monty_hall_switch(g, kN), 2.0 / 3.0, 0.002);
    check.near("3. birthday, 23 people (exact)", birthday_exact(23), 0.5072972343, 1e-9);
    check.near("   birthday, 23 people (simulated)", birthday_sim(g, 23, kN / 4), birthday_exact(23), 0.004);
    check.near("4. coupon collector, n = 6", coupon_sim(g, 6, kN / 4), coupon_exact(6), 0.05);
    check.near("5. gambler's ruin 3 -> 10, fair", ruin_sim(g, 3, 10, 0.5, kN / 10), ruin_exact(3, 10, 0.5), 0.005);
    check.near("   gambler's ruin 3 -> 10, p = 0.45", ruin_sim(g, 3, 10, 0.45, kN / 10), ruin_exact(3, 10, 0.45), 0.005);
    check.near("6. broken stick forms a triangle", broken_stick(g, kN), 0.25, 0.002);
    check.near("7. E[max of two dice]", max_two_dice(g, kN), 161.0 / 36.0, 0.005);
    check.near("8. dice with one optional re-roll", reroll_game(g, kN), 4.25, 0.005);
    check.near("9. uniforms until sum > 1", uniforms_to_exceed_one(g, kN), std::numbers::e, 0.005);
    check.near("10. random walk exit time, a = 5", walk_exit_time(g, 5, kN / 10), 25.0, 0.2);
    check.near("11. secretary n = 100, skip 37 (exact)", secretary_exact(100, 37), 0.3710, 0.0005);
    check.near("    secretary n = 100, skip 37 (simulated)", secretary_sim(g, 100, 37, kN / 10), secretary_exact(100, 37), 0.006);
    check.near("12. Bayes, P(sick | positive)", bayes_sim(g, 0.01, 0.99, 0.95, kN * 2), bayes_exact(0.01, 0.99, 0.95), 0.006);
    check.near("13. two children, P(BB | at least one B)", two_children(g, kN), 1.0 / 3.0, 0.002);
    check.near("14. pi by Monte Carlo", estimate_pi(g, kN * 2), std::numbers::pi, 0.004);
    return check.exit_code();
}
