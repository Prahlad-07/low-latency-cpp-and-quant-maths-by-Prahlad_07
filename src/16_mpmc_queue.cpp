/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-07-12
 */
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

#include "hft/common.hpp"
#include "hft/mpmc_queue.hpp"
#include "hft/timing.hpp"

struct Item {
    std::uint32_t producer;
    std::uint32_t seq;
};

int main() {
    constexpr int kProducers = 3;
    constexpr int kConsumers = 3;
    constexpr std::uint32_t kPerProducer = 500'000;
    constexpr std::uint64_t kTotal = std::uint64_t(kProducers) * kPerProducer;

    hft::MpmcQueue<Item> q(1 << 12);
    std::atomic<std::uint64_t> popped{0};
    std::atomic<std::uint64_t> checksum{0};
    std::atomic<bool> order_ok{true};

    const auto t0 = hft::now_ns();

    std::vector<std::thread> threads;
    for (int p = 0; p < kProducers; ++p) {
        threads.emplace_back([&, p] {
            for (std::uint32_t i = 0; i < kPerProducer;) {
                if (q.push(Item{static_cast<std::uint32_t>(p), i})) ++i;
                else hft::cpu_relax();
            }
        });
    }
    for (int c = 0; c < kConsumers; ++c) {
        threads.emplace_back([&] {
            std::int64_t last_seen[kProducers];
            for (auto& x : last_seen) x = -1;
            std::uint64_t local_sum = 0;
            Item it;
            while (popped.load(std::memory_order_relaxed) < kTotal) {
                if (!q.pop(it)) {
                    hft::cpu_relax();
                    continue;
                }
                popped.fetch_add(1, std::memory_order_relaxed);
                local_sum += it.seq;
                if (static_cast<std::int64_t>(it.seq) <= last_seen[it.producer]) order_ok = false;
                last_seen[it.producer] = it.seq;
            }
            checksum.fetch_add(local_sum, std::memory_order_relaxed);
        });
    }
    for (auto& t : threads) t.join();

    const auto t1 = hft::now_ns();
    const std::uint64_t expected = std::uint64_t(kProducers) * (std::uint64_t(kPerProducer) * (kPerProducer - 1) / 2);
    const bool ok = popped.load() == kTotal && checksum.load() == expected && order_ok.load();

    std::printf("MPMC %dP/%dC: %llu items, %.1f ns/item, %s\n", kProducers, kConsumers,
                static_cast<unsigned long long>(popped.load()), double(t1 - t0) / double(kTotal),
                ok ? "all delivered exactly once, in order" : "FAILED");
    std::printf("note: slower per item than SPSC. Contended CAS = cache line bouncing.\n");
    std::printf("      Lock-free guarantees progress, not speed. Prefer SPSC + one writer.\n");
    return ok ? 0 : 1;
}
