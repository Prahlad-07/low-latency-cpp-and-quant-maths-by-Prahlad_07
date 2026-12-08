/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-06-30
 */
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <thread>
#include <vector>

#include "hft/common.hpp"

struct Quote {
    std::int32_t bid, ask;
};
struct BigQuote {
    std::int64_t bid, ask, bid_qty, ask_qty;
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(std::atomic<Quote>::is_always_lock_free);
static_assert(!std::atomic<BigQuote>::is_always_lock_free);

void demo_counter() {
    std::atomic<std::uint64_t> counter{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&] {
            for (int i = 0; i < 250'000; ++i) counter.fetch_add(1, std::memory_order_relaxed);
        });
    for (auto& t : threads) t.join();
    std::printf("2. relaxed counter : %llu (expected 1000000)\n",
                static_cast<unsigned long long>(counter.load()));
}

void update_max(std::atomic<std::int64_t>& max_seen, std::int64_t v) noexcept {
    std::int64_t cur = max_seen.load(std::memory_order_relaxed);
    while (v > cur && !max_seen.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {
    }
}

void demo_cas() {
    std::atomic<std::int64_t> high{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&, t] {
            for (int i = 0; i < 100'000; ++i) update_max(high, static_cast<std::int64_t>(i) * 4 + t);
        });
    for (auto& t : threads) t.join();
    std::printf("3. CAS max         : %lld (expected 399999)\n", static_cast<long long>(high.load()));
}

struct Config {
    int max_position;
    int max_order_qty;
};
Config g_config;
std::atomic<bool> g_config_ready{false};

void demo_publish() {
    std::thread reader([] {
        while (!g_config_ready.load(std::memory_order_acquire)) hft::cpu_relax();
        std::printf("4. published config: max_position=%d max_order_qty=%d\n",
                    g_config.max_position, g_config.max_order_qty);
    });
    g_config = Config{5000, 200};
    g_config_ready.store(true, std::memory_order_release);
    reader.join();
}

int litmus(std::memory_order store_order, std::memory_order load_order, int iters) {
    std::atomic<int> x{0}, y{0};
    std::atomic<int> round{0}, done{0};
    int r1 = 0, r2 = 0, both_zero = 0;

    auto worker = [&](std::atomic<int>& mine, std::atomic<int>& other, int& r) {
        for (int i = 1; i <= iters; ++i) {
            while (round.load(std::memory_order_acquire) != i) hft::cpu_relax();
            mine.store(1, store_order);
            r = other.load(load_order);
            done.fetch_add(1, std::memory_order_release);
        }
    };
    std::thread t1(worker, std::ref(x), std::ref(y), std::ref(r1));
    std::thread t2(worker, std::ref(y), std::ref(x), std::ref(r2));

    for (int i = 1; i <= iters; ++i) {
        x.store(0);
        y.store(0);
        done.store(0);
        round.store(i, std::memory_order_release);
        while (done.load(std::memory_order_acquire) != 2) hft::cpu_relax();
        if (r1 == 0 && r2 == 0) ++both_zero;
    }
    t1.join();
    t2.join();
    return both_zero;
}

int main() {
    std::printf("1. lock-free: uint64=%d Quote(8B)=%d BigQuote(32B)=%d\n",
                std::atomic<std::uint64_t>{}.is_lock_free(), std::atomic<Quote>{}.is_lock_free(),
                std::atomic<BigQuote>{}.is_lock_free());
    demo_counter();
    demo_cas();
    demo_publish();

    if (std::thread::hardware_concurrency() >= 3) {
        constexpr int kIters = 200'000;
        const int weak = litmus(std::memory_order_release, std::memory_order_acquire, kIters);
        const int strong = litmus(std::memory_order_seq_cst, std::memory_order_seq_cst, kIters);
        std::printf("5. store-buffer test, %d rounds: both threads read 0\n", kIters);
        std::printf("   release/acquire : %d times (allowed, timing dependent)\n", weak);
        std::printf("   seq_cst         : %d times (must be 0)\n", strong);
        if (strong != 0) return 1;
    }
    return 0;
}
