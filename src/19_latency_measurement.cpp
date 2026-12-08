/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-07-30
 */
#include <cstdint>
#include <cstdio>
#include <vector>

#include "hft/common.hpp"
#include "hft/timing.hpp"

void clock_overhead() {
    constexpr int kN = 2'000'000;
    std::uint64_t sink = 0;

    auto t0 = hft::now_ns();
    for (int i = 0; i < kN; ++i) sink += hft::now_ns();
    auto t1 = hft::now_ns();
    for (int i = 0; i < kN; ++i) sink += hft::cycles();
    auto t2 = hft::now_ns();
    hft::do_not_optimize(sink);

    std::printf("1. clock cost: now_ns() %.1f ns | cycles() %.1f ns\n",
                double(t1 - t0) / kN, double(t2 - t1) / kN);

    const auto c0 = hft::cycles();
    const auto n0 = hft::now_ns();
    while (hft::now_ns() - n0 < 20'000'000) {}
    const double ticks_per_ns = double(hft::cycles() - c0) / double(hft::now_ns() - n0);
    std::printf("   tick counter runs at %.3f ticks/ns\n", ticks_per_ns);

    std::uint64_t step = ~0ull;
    for (int i = 0; i < 100'000; ++i) {
        const auto a = hft::now_ns();
        auto b = hft::now_ns();
        while (b == a) b = hft::now_ns();
        if (b - a < step) step = b - a;
    }
    std::printf("   now_ns() resolution: %llu ns (time many operations together if they are shorter)\n",
                static_cast<unsigned long long>(step));
}

[[gnu::always_inline]] inline std::uint64_t mix(std::uint64_t x) noexcept {
    x ^= x >> 33; x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull;
    return x ^ (x >> 33);
}

void dead_code() {
    constexpr int kN = 50'000'000;

    auto t0 = hft::now_ns();
    for (int i = 0; i < kN; ++i) (void)mix(static_cast<std::uint64_t>(i));
    auto t1 = hft::now_ns();
    for (int i = 0; i < kN; ++i) hft::do_not_optimize(mix(static_cast<std::uint64_t>(i)));
    auto t2 = hft::now_ns();

    std::printf("2. benchmark of mix(): result unused %.3f ns/op (a lie) | with do_not_optimize %.3f ns/op\n",
                double(t1 - t0) / kN, double(t2 - t1) / kN);
}

void percentiles_vs_average() {
    hft::LatencyHistogram h;
    for (int i = 0; i < 1'000'000; ++i) h.record(i % 1000 == 0 ? 5'000'000 : 1'000);

    const double average = (999.0 * 1'000 + 5'000'000) / 1000.0;
    std::printf("3. synthetic latency: average = %.0f ns  <- describes no real request\n", average);
    h.print("   distribution");
}

void jitter() {
    constexpr int kSamples = 3'000'000;
    hft::LatencyHistogram h;
    std::uint64_t prev = hft::now_ns();
    for (int i = 0; i < kSamples; ++i) {
        const std::uint64_t now = hft::now_ns();
        h.record(now - prev);
        prev = now;
    }
    std::printf("4. gap between consecutive clock reads on an untuned machine:\n");
    h.print("   jitter");
    std::printf("   max / p50 = %.0fx. The max is the OS taking the core away.\n",
                double(h.max()) / double(h.percentile(50) ? h.percentile(50) : 1));
}

int main() {
    clock_overhead();
    dead_code();
    percentiles_vs_average();
    jitter();
    return 0;
}
