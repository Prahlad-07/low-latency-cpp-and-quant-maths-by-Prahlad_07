/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-06-27
 */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

#include "hft/common.hpp"
#include "hft/timing.hpp"

[[gnu::noinline]] void opaque(std::int64_t&) noexcept { __asm__ __volatile__(""); }

[[gnu::noinline]] std::int64_t sum_branchy(const std::vector<int>& v) noexcept {
    std::int64_t sum = 0;
    for (int x : v) {
        if (x >= 128) {
            sum += x;
            opaque(sum);
        }
    }
    return sum;
}

[[gnu::noinline]] std::int64_t sum_branchless_mul(const std::vector<int>& v) noexcept {
    std::int64_t sum = 0;
    for (int x : v) sum += static_cast<std::int64_t>(x >= 128) * x;
    return sum;
}

[[gnu::noinline]] std::int64_t sum_branchless_mask(const std::vector<int>& v) noexcept {
    std::int64_t sum = 0;
    for (int x : v) {
        const int mask = -static_cast<int>(x >= 128);
        sum += x & mask;
    }
    return sum;
}

enum Side : std::uint8_t { Buy = 0, Sell = 1 };
inline constexpr std::int64_t kSign[2] = {+1, -1};
constexpr std::int64_t signed_qty(Side s, std::int64_t qty) noexcept { return kSign[s] * qty; }
static_assert(signed_qty(Buy, 100) == 100 && signed_qty(Sell, 100) == -100);

[[gnu::cold, gnu::noinline]] void reject(std::uint32_t qty) { std::printf("rejected qty %u\n", qty); }

inline bool check_order(std::uint32_t qty, std::uint32_t max_qty) noexcept {
    if (qty > max_qty) [[unlikely]] {
        reject(qty);
        return false;
    }
    return true;
}

template <typename F>
double time_it(F&& f, const std::vector<int>& v, int rounds, std::int64_t& result) {
    const auto t0 = hft::now_ns();
    for (int r = 0; r < rounds; ++r) result = f(v);
    const auto t1 = hft::now_ns();
    return double(t1 - t0) / (double(v.size()) * rounds);
}

int main() {
    constexpr std::size_t kN = 1 << 16;
    constexpr int kRounds = 300;

    std::vector<int> random_data(kN);
    std::mt19937 rng(7);
    for (int& x : random_data) x = static_cast<int>(rng() % 256);
    std::vector<int> sorted_data = random_data;
    std::sort(sorted_data.begin(), sorted_data.end());

    std::int64_t r1, r2, r3, r4;
    const double branchy_random = time_it(sum_branchy, random_data, kRounds, r1);
    const double branchy_sorted = time_it(sum_branchy, sorted_data, kRounds, r2);
    const double mul_random = time_it(sum_branchless_mul, random_data, kRounds, r3);
    const double mask_random = time_it(sum_branchless_mask, random_data, kRounds, r4);

    std::printf("branchy,    random data : %.2f ns/element   <- mispredicts ~50%%\n", branchy_random);
    std::printf("branchy,    sorted data : %.2f ns/element   <- same code, predictable\n", branchy_sorted);
    std::printf("branchless (multiply)   : %.2f ns/element   <- order does not matter\n", mul_random);
    std::printf("branchless (mask)       : %.2f ns/element\n", mask_random);

    const bool ok = check_order(100, 1000) && r1 == r2 && r2 == r3 && r3 == r4;
    return ok ? 0 : 1;
}
