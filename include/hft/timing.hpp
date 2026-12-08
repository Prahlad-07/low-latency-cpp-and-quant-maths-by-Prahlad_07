/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-04-24
 */
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>

#if defined(__x86_64__)
#include <x86intrin.h>
#endif

namespace hft {

inline std::uint64_t now_ns() noexcept {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}

inline std::uint64_t cycles() noexcept {
#if defined(__x86_64__)
    return __rdtsc();
#elif defined(__aarch64__)
    std::uint64_t v;
    __asm__ __volatile__("mrs %0, cntvct_el0" : "=r"(v));
    return v;
#else
    return now_ns();
#endif
}

class LatencyHistogram {
    static constexpr int kSubBits = 4;
    static constexpr std::uint64_t kSub = 1u << kSubBits;

    std::array<std::uint64_t, 64 * kSub> counts_{};
    std::uint64_t n_ = 0;
    std::uint64_t min_ = ~0ull;
    std::uint64_t max_ = 0;

    static std::size_t index_of(std::uint64_t v) noexcept {
        if (v < kSub) return static_cast<std::size_t>(v);
        const int msb = 63 - std::countl_zero(v);
        const int shift = msb - kSubBits;
        return (static_cast<std::size_t>(shift + 1) << kSubBits) + ((v >> shift) & (kSub - 1));
    }
    static std::uint64_t value_of(std::size_t idx) noexcept {
        if (idx < kSub) return idx;
        const int shift = static_cast<int>(idx >> kSubBits) - 1;
        return (kSub + (idx & (kSub - 1))) << shift;
    }

public:
    void record(std::uint64_t v) noexcept {
        ++counts_[index_of(v)];
        ++n_;
        min_ = std::min(min_, v);
        max_ = std::max(max_, v);
    }

    std::uint64_t count() const noexcept { return n_; }
    std::uint64_t min() const noexcept { return n_ ? min_ : 0; }
    std::uint64_t max() const noexcept { return max_; }

    std::uint64_t percentile(double p) const noexcept {
        if (n_ == 0) return 0;
        auto target = static_cast<std::uint64_t>(p / 100.0 * static_cast<double>(n_) + 0.5);
        target = std::clamp<std::uint64_t>(target, 1, n_);
        std::uint64_t seen = 0;
        for (std::size_t i = 0; i < counts_.size(); ++i) {
            seen += counts_[i];
            if (seen >= target) return std::clamp(value_of(i), min_, max_);
        }
        return max_;
    }

    void print(const char* name, const char* unit = "ns") const {
        std::printf("%-28s n=%-9llu min=%-6llu p50=%-6llu p99=%-6llu p99.9=%-7llu max=%llu %s\n",
                    name,
                    static_cast<unsigned long long>(n_),
                    static_cast<unsigned long long>(min()),
                    static_cast<unsigned long long>(percentile(50)),
                    static_cast<unsigned long long>(percentile(99)),
                    static_cast<unsigned long long>(percentile(99.9)),
                    static_cast<unsigned long long>(max_), unit);
    }
};

}
