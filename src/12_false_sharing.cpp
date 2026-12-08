/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-06-20
 */


#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <thread>
#include "hft/common.hpp"
#include "hft/timing.hpp"



struct SharedLine {
    std::atomic<std::uint64_t> a{0};
    std::atomic<std::uint64_t> b{0};
};

struct SeparateLines {
    alignas(hft::kCacheLine) std::atomic<std::uint64_t> a{0};
    alignas(hft::kCacheLine) std::atomic<std::uint64_t> b{0};
};

static_assert(sizeof(SharedLine) == 16);
static_assert(sizeof(SeparateLines) == 2 * hft::kCacheLine);

template <typename Counters>
double run(std::uint64_t iters) {
    Counters c;
    std::atomic<bool> go{false};

    auto work = [&](std::atomic<std::uint64_t>& counter) {
        while (!go.load(std::memory_order_acquire)) hft::cpu_relax();
        for (std::uint64_t i = 0; i < iters; ++i) counter.fetch_add(1, std::memory_order_relaxed);
    };

    std::thread t1(work, std::ref(c.a));
    std::thread t2(work, std::ref(c.b));
    const auto start = hft::now_ns();
    go.store(true, std::memory_order_release);
    t1.join();
    t2.join();
    const auto end = hft::now_ns();

    if (c.a.load() != iters || c.b.load() != iters) std::printf("counter mismatch!\n");
    return double(end - start) / double(iters);
}


int main() {
    constexpr std::uint64_t kIters = 20'000'000;
    if (std::thread::hardware_concurrency() < 2) {
        std::printf("needs at least 2 cores\n");
        return 0;
    }

    const double shared = run<SharedLine>(kIters);
    const double separate = run<SeparateLines>(kIters);

    std::printf("cache line size assumed: %zu bytes\n", hft::kCacheLine);
    std::printf("same cache line      : %.2f ns per increment\n", shared);
    std::printf("separate cache lines : %.2f ns per increment\n", separate);
    std::printf("slowdown from false sharing: %.1fx\n", shared / separate);
    return 0;
}
