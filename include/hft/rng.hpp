/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-03-30
 */
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>

namespace hft {

class Rng {
    std::uint64_t s_[4];
    double spare_ = 0.0;
    bool has_spare_ = false;

    static constexpr std::uint64_t rotl(std::uint64_t x, int k) noexcept {
        return (x << k) | (x >> (64 - k));
    }

public:
    using result_type = std::uint64_t;
    static constexpr result_type min() noexcept { return 0; }
    static constexpr result_type max() noexcept { return ~0ull; }

    explicit Rng(std::uint64_t seed) noexcept {
        for (auto& word : s_) {
            std::uint64_t z = (seed += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            word = z ^ (z >> 31);
        }
    }

    std::uint64_t operator()() noexcept {
        const std::uint64_t result = rotl(s_[1] * 5, 7) * 9;
        const std::uint64_t t = s_[1] << 17;
        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];
        s_[2] ^= t;
        s_[3] = rotl(s_[3], 45);
        return result;
    }

    double uniform() noexcept { return static_cast<double>((*this)() >> 11) * 0x1.0p-53; }
    double uniform(double lo, double hi) noexcept { return lo + (hi - lo) * uniform(); }

    std::uint64_t below(std::uint64_t n) noexcept {
        return static_cast<std::uint64_t>((static_cast<unsigned __int128>((*this)()) * n) >> 64);
    }

    bool coin(double p_true = 0.5) noexcept { return uniform() < p_true; }

    double normal() noexcept {
        if (has_spare_) {
            has_spare_ = false;
            return spare_;
        }
        const double u1 = 1.0 - uniform();
        const double u2 = uniform();
        const double r = std::sqrt(-2.0 * std::log(u1));
        const double theta = 2.0 * std::numbers::pi * u2;
        spare_ = r * std::sin(theta);
        has_spare_ = true;
        return r * std::cos(theta);
    }
};

class Checker {
    int failed_ = 0;

public:
    void near(const char* name, double got, double expected, double tolerance) {
        const bool ok = std::fabs(got - expected) <= tolerance;
        std::printf("  %-46s got %-14.8g expected %-14.8g %s\n", name, got, expected, ok ? "ok" : "FAIL");
        if (!ok) ++failed_;
    }
    void is_true(const char* name, bool condition) {
        std::printf("  %-46s %s\n", name, condition ? "ok" : "FAIL");
        if (!condition) ++failed_;
    }
    int exit_code() const noexcept { return failed_ == 0 ? 0 : 1; }
};

}
