/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-23
 */
#include <cstdint>
#include <cstdio>
#include <vector>

#include "hft/common.hpp"
#include "hft/timing.hpp"

struct Tick {
    std::int64_t bid, ask;
};

struct IStrategy {
    virtual ~IStrategy() = default;
    virtual void on_tick(const Tick& t) noexcept = 0;
};
struct VirtualSpread final : IStrategy {
    std::int64_t acc = 0;
    void on_tick(const Tick& t) noexcept override { acc += t.ask - t.bid; }
};

template <typename Derived>
struct StrategyBase {
    void on_tick(const Tick& t) noexcept {
        static_cast<Derived*>(this)->handle(t);
    }
};
struct CrtpSpread : StrategyBase<CrtpSpread> {
    std::int64_t acc = 0;
    void handle(const Tick& t) noexcept { acc += t.ask - t.bid; }
};

struct StrategyBase23 {
    void on_tick(this auto& self, const Tick& t) noexcept { self.handle(t); }
};
struct Spread23 : StrategyBase23 {
    std::int64_t acc = 0;
    void handle(const Tick& t) noexcept { acc += t.ask - t.bid; }
};

template <typename Strategy>
[[gnu::noinline]] void run_static(Strategy& s, const std::vector<Tick>& ticks) noexcept {
    for (const Tick& t : ticks) s.on_tick(t);
}

[[gnu::noinline]] void run_virtual(IStrategy& s, const std::vector<Tick>& ticks) noexcept {
    for (const Tick& t : ticks) s.on_tick(t);
}

int main() {
    constexpr int kTicks = 1 << 16;
    constexpr int kRounds = 300;
    std::vector<Tick> ticks(kTicks);
    for (int i = 0; i < kTicks; ++i) ticks[i] = {100 + i % 7, 101 + i % 11};

    VirtualSpread v;
    CrtpSpread c;
    Spread23 d;

    IStrategy* volatile hidden = &v;
    IStrategy* vp = hidden;

    auto t0 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) run_virtual(*vp, ticks);
    auto t1 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) run_static(c, ticks);
    auto t2 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) run_static(d, ticks);
    auto t3 = hft::now_ns();

    const double n = double(kTicks) * kRounds;
    std::printf("virtual       : %.3f ns/tick (acc=%lld)\n", double(t1 - t0) / n, static_cast<long long>(v.acc));
    std::printf("CRTP          : %.3f ns/tick (acc=%lld)\n", double(t2 - t1) / n, static_cast<long long>(c.acc));
    std::printf("deducing this : %.3f ns/tick (acc=%lld)\n", double(t3 - t2) / n, static_cast<long long>(d.acc));
    std::printf("sizeof: virtual=%zu crtp=%zu (no vptr)\n", sizeof(VirtualSpread), sizeof(CrtpSpread));

    return (v.acc == c.acc && c.acc == d.acc) ? 0 : 1;
}
