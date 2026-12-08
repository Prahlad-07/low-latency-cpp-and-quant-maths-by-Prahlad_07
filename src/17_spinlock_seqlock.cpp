/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-07-20
 */
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#include "hft/common.hpp"
#include "hft/seqlock.hpp"
#include "hft/spinlock.hpp"
#include "hft/timing.hpp"

template <typename Lock>
double contended_increment(int threads, int iters, std::uint64_t& result) {
    Lock lock;
    std::uint64_t counter = 0;
    std::vector<std::thread> pool;

    const auto t0 = hft::now_ns();
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (int i = 0; i < iters; ++i) {
                std::lock_guard guard(lock);
                ++counter;
            }
        });
    for (auto& th : pool) th.join();
    const auto t1 = hft::now_ns();

    result = counter;
    return double(t1 - t0) / (double(threads) * iters);
}

struct Quote {
    std::int64_t bid;
    std::int64_t ask;
    std::uint32_t bid_qty;
    std::uint32_t ask_qty;
};

bool test_seqlock() {
    hft::SeqLock<Quote> latest;
    latest.store(Quote{100, 101, 1, 1});

    std::atomic<bool> stop{false};
    std::atomic<bool> torn{false};
    std::atomic<std::uint64_t> reads{0};

    std::vector<std::thread> readers;
    for (int r = 0; r < 2; ++r)
        readers.emplace_back([&] {
            std::uint64_t n = 0;
            while (!stop.load(std::memory_order_relaxed)) {
                const Quote q = latest.load();
                if (q.ask != q.bid + 1 || q.bid_qty != q.ask_qty) torn = true;
                ++n;
            }
            reads.fetch_add(n);
        });

    constexpr int kWrites = 2'000'000;
    for (int i = 0; i < kWrites; ++i) {
        const auto qty = static_cast<std::uint32_t>(i);
        latest.store(Quote{100 + i, 101 + i, qty, qty});
    }
    stop = true;
    for (auto& t : readers) t.join();

    const Quote last = latest.load();
    std::printf("seqlock : %d writes, %llu consistent reads, torn reads: %s\n", kWrites,
                static_cast<unsigned long long>(reads.load()), torn ? "YES (bug)" : "none");
    return !torn && last.bid == 100 + kWrites - 1;
}

int main() {
    constexpr int kThreads = 2;
    constexpr int kIters = 2'000'000;

    std::uint64_t r1 = 0, r2 = 0;
    const double spin = contended_increment<hft::Spinlock>(kThreads, kIters, r1);
    const double mtx = contended_increment<std::mutex>(kThreads, kIters, r2);

    std::printf("spinlock  : %.1f ns per lock/unlock (%d threads)\n", spin, kThreads);
    std::printf("std::mutex: %.1f ns per lock/unlock (%d threads)\n", mtx, kThreads);
    std::printf("  spinlock wins only with tiny critical sections and one core per thread;\n");
    std::printf("  if the holder gets descheduled, every waiter burns its whole time slice.\n");

    const bool counts_ok = r1 == std::uint64_t(kThreads) * kIters && r2 == r1;
    const bool seq_ok = test_seqlock();
    return (counts_ok && seq_ok) ? 0 : 1;
}
