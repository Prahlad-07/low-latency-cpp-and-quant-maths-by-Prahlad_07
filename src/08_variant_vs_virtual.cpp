/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-26
 */
#include <cstdint>
#include <cstdio>
#include <memory>
#include <variant>
#include <vector>

#include "hft/common.hpp"
#include "hft/timing.hpp"

struct Stats {
    std::uint64_t adds = 0, cancels = 0, traded_qty = 0;
};

struct Add    { std::uint64_t id; std::uint32_t px, qty; };
struct Cancel { std::uint64_t id; };
struct Exec   { std::uint64_t id; std::uint32_t qty; };

using Message = std::variant<Add, Cancel, Exec>;

template <typename... Fs>
struct overloaded : Fs... {
    using Fs::operator()...;
};

[[gnu::noinline]] void process_variant(const std::vector<Message>& msgs, Stats& s) {
    for (const Message& m : msgs) {
        std::visit(overloaded{
                       [&](const Add&) { ++s.adds; },
                       [&](const Cancel&) { ++s.cancels; },
                       [&](const Exec& e) { s.traded_qty += e.qty; },
                   },
                   m);
    }
}

struct IMessage {
    virtual ~IMessage() = default;
    virtual void apply(Stats& s) const noexcept = 0;
};
struct VAdd final : IMessage {
    std::uint64_t id; std::uint32_t px, qty;
    VAdd(std::uint64_t i, std::uint32_t p, std::uint32_t q) : id(i), px(p), qty(q) {}
    void apply(Stats& s) const noexcept override { ++s.adds; }
};
struct VCancel final : IMessage {
    std::uint64_t id;
    explicit VCancel(std::uint64_t i) : id(i) {}
    void apply(Stats& s) const noexcept override { ++s.cancels; }
};
struct VExec final : IMessage {
    std::uint64_t id; std::uint32_t qty;
    VExec(std::uint64_t i, std::uint32_t q) : id(i), qty(q) {}
    void apply(Stats& s) const noexcept override { s.traded_qty += qty; }
};

[[gnu::noinline]] void process_virtual(const std::vector<std::unique_ptr<IMessage>>& msgs, Stats& s) {
    for (const auto& m : msgs) m->apply(s);
}

int main() {
    constexpr int kMsgs = 1 << 18;
    constexpr int kRounds = 40;

    std::vector<Message> vmsgs;
    std::vector<std::unique_ptr<IMessage>> pmsgs;
    vmsgs.reserve(kMsgs);
    pmsgs.reserve(kMsgs);

    std::uint64_t rng = 88172645463325252ull;
    for (int i = 0; i < kMsgs; ++i) {
        rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
        const auto id = static_cast<std::uint64_t>(i);
        switch (rng % 3) {
            case 0: vmsgs.emplace_back(Add{id, 100, 10}); pmsgs.push_back(std::make_unique<VAdd>(id, 100, 10)); break;
            case 1: vmsgs.emplace_back(Cancel{id});       pmsgs.push_back(std::make_unique<VCancel>(id)); break;
            default: vmsgs.emplace_back(Exec{id, 5});     pmsgs.push_back(std::make_unique<VExec>(id, 5)); break;
        }
    }

    Stats a, b;
    auto t0 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) process_variant(vmsgs, a);
    auto t1 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) process_virtual(pmsgs, b);
    auto t2 = hft::now_ns();

    const double n = double(kMsgs) * kRounds;
    std::printf("sizeof(Message) = %zu bytes, stored inline in the vector\n", sizeof(Message));
    std::printf("variant + visit : %.2f ns/msg\n", double(t1 - t0) / n);
    std::printf("virtual + heap  : %.2f ns/msg\n", double(t2 - t1) / n);
    std::printf("adds=%llu cancels=%llu traded=%llu\n",
                static_cast<unsigned long long>(a.adds), static_cast<unsigned long long>(a.cancels),
                static_cast<unsigned long long>(a.traded_qty));

    return (a.adds == b.adds && a.cancels == b.cancels && a.traded_qty == b.traded_qty) ? 0 : 1;
}
