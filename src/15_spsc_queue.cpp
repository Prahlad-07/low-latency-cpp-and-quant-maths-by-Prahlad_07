/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-07-04
 */

 
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>

#include "hft/common.hpp"
#include "hft/spsc_queue.hpp"
#include "hft/timing.hpp"

template <typename T>
class MutexQueue {
    std::mutex m_;
    std::queue<T> q_;
public:
    bool push(const T& v) {
        std::lock_guard lk(m_);
        q_.push(v);
        return true;
    }
    bool pop(T& out) {
        std::lock_guard lk(m_);
        if (q_.empty()) return false;
        out = q_.front();
        q_.pop();
        return true;
    }
};

template <typename Queue>
double run(Queue& q, std::uint64_t n) {
    bool ok = true;
    std::uint64_t sum = 0;

    const auto t0 = hft::now_ns();
    std::thread consumer([&] {
        std::uint64_t v = 0;
        for (std::uint64_t expected = 0; expected < n;) {
            if (q.pop(v)) {
                if (v != expected) ok = false;
                sum += v;
                ++expected;
            } else {
                hft::cpu_relax();
            }
        }
    });
    for (std::uint64_t i = 0; i < n;) {
        if (q.push(i)) ++i;
        else hft::cpu_relax();
    }
    consumer.join();
    const auto t1 = hft::now_ns();

    if (!ok || sum != n * (n - 1) / 2) return -1.0;
    return double(t1 - t0) / double(n);
}

int main() {
    constexpr std::uint64_t kN = 5'000'000;

    auto spsc = std::make_unique<hft::SpscQueue<std::uint64_t, 1 << 14>>();
    MutexQueue<std::uint64_t> locked;

    const double lock_free = run(*spsc, kN);
    const double with_mutex = run(locked, kN);

    std::printf("SPSC lock-free queue : %.1f ns/message (%.1f M msg/s)\n", lock_free, 1000.0 / lock_free);
    std::printf("mutex + std::queue   : %.1f ns/message (%.1f M msg/s)\n", with_mutex, 1000.0 / with_mutex);
    std::printf("sizeof(SpscQueue)    : %zu bytes, capacity %zu\n", sizeof(*spsc), spsc->capacity());

    return (lock_free > 0 && with_mutex > 0) ? 0 : 1;
}
