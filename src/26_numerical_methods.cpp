/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-09-05
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

#include "hft/rng.hpp"

template <typename F>
double bisect(F&& f, double lo, double hi, double tol = 1e-12) {
    double flo = f(lo);
    for (int i = 0; i < 200 && hi - lo > tol; ++i) {
        const double mid = 0.5 * (lo + hi);
        const double fmid = f(mid);
        if ((fmid < 0) == (flo < 0)) { lo = mid; flo = fmid; }
        else hi = mid;
    }
    return 0.5 * (lo + hi);
}

template <typename F, typename DF>
double newton(F&& f, DF&& df, double x, int* iterations = nullptr, double tol = 1e-13) {
    int i = 0;
    for (; i < 100; ++i) {
        const double step = f(x) / df(x);
        x -= step;
        if (std::fabs(step) < tol) break;
    }
    if (iterations) *iterations = i + 1;
    return x;
}

constexpr double sqrt_newton(double a) noexcept {
    if (a <= 0) return 0;
    double x = a > 1 ? a : 1;
    for (int i = 0; i < 100; ++i) {
        const double next = 0.5 * (x + a / x);
        if (next == x) break;
        x = next;
    }
    return x;
}



constexpr std::uint64_t isqrt(std::uint64_t n) noexcept {
    std::uint64_t lo = 0, hi = 1ull << 32;
    while (lo + 1 < hi) {
        const std::uint64_t mid = lo + (hi - lo) / 2;
        if (mid * mid <= n) lo = mid; else hi = mid;
    }
    return lo;
}
static_assert(isqrt(0) == 0 && isqrt(15) == 3 && isqrt(16) == 4 && isqrt(1'000'000'007ull) == 31622);

constexpr double fast_pow(double x, std::int64_t n) noexcept {
    if (n < 0) { x = 1.0 / x; n = -n; }
    double result = 1.0;
    while (n) {
        if (n & 1) result *= x;
        x *= x;
        n >>= 1;
    }
    return result;
}
static_assert(fast_pow(2.0, 10) == 1024.0 && fast_pow(2.0, -2) == 0.25);

template <std::size_t N>
constexpr double horner(const double (&coef)[N], double x) noexcept {
    double r = 0.0;
    for (std::size_t i = N; i-- > 0;) r = r * x + coef[i];
    return r;
}

template <typename F>
double simpson(F&& f, double a, double b, int n = 1000) {
    const double h = (b - a) / n;
    double s = f(a) + f(b);
    for (int i = 1; i < n; ++i) s += f(a + i * h) * (i % 2 ? 4.0 : 2.0);
    return s * h / 3.0;
}

template <typename F>
double derivative(F&& f, double x, double h = 1e-5) { return (f(x + h) - f(x - h)) / (2.0 * h); }

inline double norm_pdf(double x) noexcept {
    return std::exp(-0.5 * x * x) / std::sqrt(2.0 * std::numbers::pi);
}
inline double norm_cdf(double x) noexcept { return 0.5 * std::erfc(-x / std::numbers::sqrt2); }

inline double norm_inv_cdf(double p) noexcept {
    double x = 0.0;
    for (int i = 0; i < 100; ++i) {
        const double step = (norm_cdf(x) - p) / norm_pdf(x);
        x -= step;
        if (std::fabs(step) < 1e-14) break;
    }
    return x;
}

inline bool almost_equal(double a, double b, double rel = 1e-9, double abs = 1e-12) noexcept {
    return std::fabs(a - b) <= std::max(abs, rel * std::max(std::fabs(a), std::fabs(b)));
}

struct Roots { double small, large; };
inline Roots quadratic_stable(double a, double b, double c) noexcept {
    const double disc = std::sqrt(b * b - 4 * a * c);
    const double q = -0.5 * (b + std::copysign(disc, b));
    return {c / q, q / a};
}
inline Roots quadratic_naive(double a, double b, double c) noexcept {
    const double disc = std::sqrt(b * b - 4 * a * c);
    return {(-b + disc) / (2 * a), (-b - disc) / (2 * a)};
}

int main() {
    hft::Checker check;

    std::printf("1. root finding: solve x^3 - 2x - 5 = 0\n");
    auto f = [](double x) { return x * x * x - 2 * x - 5; };
    auto df = [](double x) { return 3 * x * x - 2; };
    int iters = 0;
    check.near("bisection on [2, 3]", bisect(f, 2, 3), 2.0945514815423265, 1e-10);
    check.near("Newton from x = 2", newton(f, df, 2.0, &iters), 2.0945514815423265, 1e-12);
    std::printf("  Newton needed %d iterations; bisection needs ~40 for the same accuracy\n", iters);

    std::printf("2. sqrt / pow / Horner\n");
    check.near("sqrt_newton(2)", sqrt_newton(2.0), std::numbers::sqrt2, 1e-15);
    check.near("fast_pow(1.0001, 10000) ~ e", fast_pow(1.0001, 10000), std::pow(1.0001, 10000), 1e-10);
    const double coef[] = {1, -3, 0, 2};
    check.near("Horner 1 - 3x + 2x^3 at x = 2", horner(coef, 2.0), 11.0, 1e-15);

    std::printf("3. calculus\n");
    check.near("Simpson: integral of sin on [0, pi]", simpson([](double x) { return std::sin(x); }, 0, std::numbers::pi), 2.0, 1e-10);
    check.near("Simpson: integral of normal pdf on [-1.96, 1.96]", simpson(norm_pdf, -1.96, 1.96), 0.95, 1e-4);
    check.near("d/dx exp(x) at 1", derivative([](double x) { return std::exp(x); }, 1.0), std::numbers::e, 1e-9);

    std::printf("4. normal distribution\n");
    check.near("Phi(0)", norm_cdf(0.0), 0.5, 1e-16);
    check.near("Phi(1.96)", norm_cdf(1.96), 0.9750021049, 1e-9);
    check.near("Phi(1) - Phi(-1)  (68% rule)", norm_cdf(1) - norm_cdf(-1), 0.6826894921, 1e-9);
    check.near("Phi(3) - Phi(-3)  (99.7% rule)", norm_cdf(3) - norm_cdf(-3), 0.9973002039, 1e-9);
    check.near("inverse: Phi^-1(0.975)", norm_inv_cdf(0.975), 1.9599639845, 1e-9);
    check.near("inverse: Phi^-1(0.01)  (1% VaR quantile)", norm_inv_cdf(0.01), -2.3263478740, 1e-9);
    check.is_true("tail: Phi(-10) > 0 thanks to erfc", norm_cdf(-10.0) > 0.0 && norm_cdf(-10.0) < 1e-22);

    std::printf("5. floating point\n");
    check.is_true("0.1 + 0.2 != 0.3 exactly", 0.1 + 0.2 != 0.3);
    check.is_true("almost_equal(0.1 + 0.2, 0.3)", almost_equal(0.1 + 0.2, 0.3));
    check.is_true("1e16 + 1 == 1e16 (absorbed)", 1e16 + 1.0 == 1e16);
    check.is_true("NaN != NaN", std::isnan(std::nan("")) && !(std::nan("") == std::nan("")));
    std::printf("  epsilon = %.3e (gap between 1.0 and the next double)\n", std::numeric_limits<double>::epsilon());

    const Roots good = quadratic_stable(1, -1e8, 1), bad = quadratic_naive(1, -1e8, 1);
    check.near("small root, stable formula", good.small, 1e-8, 1e-20);
    std::printf("  %-46s got %-14.8g (cancellation: relative error %.0f%%)\n", "small root, textbook formula",
                std::min(bad.small, bad.large), 100.0 * std::fabs(std::min(bad.small, bad.large) - 1e-8) / 1e-8);

    const double tiny = 1e-12;
    check.near("log1p(1e-12)", std::log1p(tiny), 1e-12, 1e-24);
    std::printf("  %-46s got %-14.8g (wrong in the 5th digit)\n", "log(1 + 1e-12)", std::log(1.0 + tiny));

    return check.exit_code();
}
