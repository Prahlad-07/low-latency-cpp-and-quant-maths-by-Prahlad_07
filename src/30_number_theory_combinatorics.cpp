/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-09-29
 */
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "hft/rng.hpp"

using u64 = std::uint64_t;
using i64 = std::int64_t;
using u128 = unsigned __int128;

constexpr u64 gcd(u64 a, u64 b) noexcept {
    while (b) { const u64 t = a % b; a = b; b = t; }
    return a;
}
constexpr u64 lcm(u64 a, u64 b) noexcept { return a / gcd(a, b) * b; }
static_assert(gcd(240, 46) == 2 && gcd(17, 5) == 1 && lcm(4, 6) == 12);

struct Bezout { i64 g, x, y; };
constexpr Bezout ext_gcd(i64 a, i64 b) noexcept {
    i64 x0 = 1, y0 = 0, x1 = 0, y1 = 1;
    while (b) {
        const i64 q = a / b;
        i64 t = a - q * b; a = b; b = t;
        t = x0 - q * x1; x0 = x1; x1 = t;
        t = y0 - q * y1; y0 = y1; y1 = t;
    }
    return {a, x0, y0};
}
static_assert(ext_gcd(240, 46).g == 2 && 240 * ext_gcd(240, 46).x + 46 * ext_gcd(240, 46).y == 2);

constexpr u64 mul_mod(u64 a, u64 b, u64 m) noexcept { return static_cast<u64>(static_cast<u128>(a) * b % m); }

constexpr u64 pow_mod(u64 a, u64 e, u64 m) noexcept {
    u64 result = 1 % m;
    a %= m;
    while (e) {
        if (e & 1) result = mul_mod(result, a, m);
        a = mul_mod(a, a, m);
        e >>= 1;
    }
    return result;
}
static_assert(pow_mod(2, 10, 1000) == 24 && pow_mod(3, 200, 13) == 9);

constexpr u64 inv_mod(u64 a, u64 m) noexcept {
    const Bezout b = ext_gcd(static_cast<i64>(a % m), static_cast<i64>(m));
    return static_cast<u64>((b.x % static_cast<i64>(m) + static_cast<i64>(m)) % static_cast<i64>(m));
}
inline constexpr u64 kMod = 1'000'000'007;
static_assert(inv_mod(3, 11) == 4 && mul_mod(inv_mod(123456, kMod), 123456, kMod) == 1);
static_assert(inv_mod(123456, kMod) == pow_mod(123456, kMod - 2, kMod));

std::vector<bool> sieve(std::size_t n) {
    std::vector<bool> is_prime(n + 1, true);
    is_prime[0] = false;
    if (n >= 1) is_prime[1] = false;
    for (std::size_t p = 2; p * p <= n; ++p)
        if (is_prime[p])
            for (std::size_t m = p * p; m <= n; m += p) is_prime[m] = false;
    return is_prime;
}

constexpr bool is_prime(u64 n) noexcept {
    if (n < 2) return false;
    constexpr u64 bases[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
    for (u64 p : bases) {
        if (n == p) return true;
        if (n % p == 0) return false;
    }
    u64 d = n - 1;
    int s = 0;
    while ((d & 1) == 0) { d >>= 1; ++s; }
    for (u64 a : bases) {
        u64 x = pow_mod(a, d, n);
        if (x == 1 || x == n - 1) continue;
        bool composite = true;
        for (int r = 1; r < s && composite; ++r) {
            x = mul_mod(x, x, n);
            if (x == n - 1) composite = false;
        }
        if (composite) return false;
    }
    return true;
}
static_assert(is_prime(kMod) && is_prime((1ull << 61) - 1));
static_assert(!is_prime(561) && !is_prime(1'000'000'007ull * 998'244'353ull));

constexpr u64 n_choose_r(u64 n, u64 r) noexcept {
    if (r > n) return 0;
    if (r > n - r) r = n - r;
    u64 result = 1;
    for (u64 i = 1; i <= r; ++i) result = result * (n - r + i) / i;
    return result;
}
static_assert(n_choose_r(10, 3) == 120 && n_choose_r(52, 5) == 2'598'960 && n_choose_r(60, 30) == 118'264'581'564'861'424ull);

template <std::size_t N>
struct BinomialTable {
    std::array<u64, N + 1> fact{}, inv_fact{};
    constexpr BinomialTable() noexcept {
        fact[0] = 1;
        for (std::size_t i = 1; i <= N; ++i) fact[i] = mul_mod(fact[i - 1], i, kMod);
        inv_fact[N] = pow_mod(fact[N], kMod - 2, kMod);
        for (std::size_t i = N; i > 0; --i) inv_fact[i - 1] = mul_mod(inv_fact[i], i, kMod);
    }
    constexpr u64 choose(std::size_t n, std::size_t r) const noexcept {
        return r > n ? 0 : mul_mod(mul_mod(fact[n], inv_fact[r], kMod), inv_fact[n - r], kMod);
    }
};
inline constexpr BinomialTable<1000> kBinom;
static_assert(kBinom.choose(10, 3) == 120 && kBinom.choose(60, 30) == 118'264'581'564'861'424ull % kMod);

constexpr u64 catalan(u64 n) noexcept { return n_choose_r(2 * n, n) / (n + 1); }
static_assert(catalan(0) == 1 && catalan(3) == 5 && catalan(10) == 16796);

constexpr u64 derangements(u64 n) noexcept {
    u64 a = 1, b = 0;
    for (u64 i = 2; i <= n; ++i) { const u64 c = (i - 1) * (a + b); a = b; b = c; }
    return n == 0 ? a : b;
}
static_assert(derangements(4) == 9 && derangements(5) == 44);

constexpr u64 stars_and_bars(u64 n, u64 k) noexcept { return n_choose_r(n + k - 1, k - 1); }
static_assert(stars_and_bars(5, 3) == 21);

constexpr u64 factorial_trailing_zeros(u64 n) noexcept {
    u64 count = 0;
    for (n /= 5; n; n /= 5) count += n;
    return count;
}
static_assert(factorial_trailing_zeros(100) == 24 && factorial_trailing_zeros(1000) == 249);

struct FibPair { u64 f, f_next; };
constexpr FibPair fib_pair(u64 n) noexcept {
    if (n == 0) return {0, 1};
    const FibPair h = fib_pair(n / 2);
    const u64 c = h.f * (2 * h.f_next - h.f);
    const u64 d = h.f * h.f + h.f_next * h.f_next;
    return n % 2 ? FibPair{d, c + d} : FibPair{c, d};
}
constexpr u64 fibonacci(u64 n) noexcept { return fib_pair(n).f; }
static_assert(fibonacci(10) == 55 && fibonacci(90) == 2'880'067'194'370'816'120ull);

int main() {
    hft::Checker check;
    std::printf("all static_asserts passed at compile time; run-time checks:\n");

    const auto primes = sieve(1'000'000);
    std::size_t count = 0;
    bool agree = true;
    for (std::size_t i = 0; i < primes.size(); ++i) {
        count += primes[i];
        agree = agree && primes[i] == is_prime(i);
    }
    check.is_true("78498 primes below 1,000,000", count == 78498);
    check.is_true("Miller-Rabin agrees with the sieve on 0..1e6", agree);

    std::vector<u64> row{1};
    for (int n = 1; n <= 1000; ++n) {
        std::vector<u64> next(row.size() + 1, 1);
        for (std::size_t r = 1; r < row.size(); ++r) next[r] = (row[r - 1] + row[r]) % kMod;
        row = std::move(next);
    }
    bool pascal_ok = true;
    for (std::size_t r = 0; r <= 1000; ++r) pascal_ok = pascal_ok && row[r] == kBinom.choose(1000, r);
    check.is_true("C(1000, r) mod p: table == Pascal's triangle", pascal_ok);

    check.near("derangements(12) / 12! -> 1/e", double(derangements(12)) / 479001600.0, 0.36787944, 1e-8);
    check.is_true("poker: P(flush-type hand) uses C(52,5) = 2598960", n_choose_r(52, 5) == 2598960);
    std::printf("  fib(90) = %llu, catalan(15) = %llu, 3^-1 mod 1e9+7 = %llu\n",
                static_cast<unsigned long long>(fibonacci(90)), static_cast<unsigned long long>(catalan(15)),
                static_cast<unsigned long long>(inv_mod(3, kMod)));
    return check.exit_code();
}
