/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-06-11
 */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numeric>
#include <random>
#include <vector>

#include "hft/common.hpp"
#include "hft/timing.hpp"

struct Node {
    std::int64_t value;
    Node* next;
};

void contiguous_vs_list() {
    constexpr std::size_t kN = 1 << 21;

    std::vector<std::int64_t> vec(kN);
    std::iota(vec.begin(), vec.end(), 0);

    std::vector<Node> nodes(kN);
    std::vector<std::uint32_t> order(kN);
    std::iota(order.begin(), order.end(), 0u);
    std::shuffle(order.begin(), order.end(), std::mt19937(42));
    for (std::size_t i = 0; i < kN; ++i) {
        nodes[order[i]].value = static_cast<std::int64_t>(i);
        nodes[order[i]].next = (i + 1 < kN) ? &nodes[order[i + 1]] : nullptr;
    }
    const Node* head = &nodes[order[0]];

    auto t0 = hft::now_ns();
    std::int64_t s1 = 0;
    for (std::int64_t v : vec) s1 += v;
    hft::do_not_optimize(s1);
    auto t1 = hft::now_ns();
    std::int64_t s2 = 0;
    for (const Node* p = head; p; p = p->next) s2 += p->value;
    hft::do_not_optimize(s2);
    auto t2 = hft::now_ns();

    std::printf("1. sum of %zu values\n", kN);
    std::printf("   vector (sequential)     : %6.2f ns/element\n", double(t1 - t0) / kN);
    std::printf("   linked (pointer chasing): %6.2f ns/element  (%s)\n", double(t2 - t1) / kN,
                s1 == s2 ? "same result" : "MISMATCH");
}

struct OrderAoS {
    std::uint64_t id;
    std::int64_t price;
    std::uint32_t qty;
    std::uint32_t flags;
    std::uint64_t timestamp;
    char client[32];
};
static_assert(sizeof(OrderAoS) == 64);

struct OrdersSoA {
    std::vector<std::uint64_t> id;
    std::vector<std::int64_t> price;
    std::vector<std::uint32_t> qty;
    std::vector<std::uint32_t> flags;
    std::vector<std::uint64_t> timestamp;
};

void aos_vs_soa() {
    constexpr std::size_t kN = 1 << 20;
    constexpr int kRounds = 20;

    std::vector<OrderAoS> aos(kN);
    OrdersSoA soa;
    soa.qty.resize(kN);
    for (std::size_t i = 0; i < kN; ++i) {
        aos[i].qty = static_cast<std::uint32_t>(i % 100);
        soa.qty[i] = static_cast<std::uint32_t>(i % 100);
    }

    std::uint64_t s1 = 0, s2 = 0;
    auto t0 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) {
        for (const OrderAoS& o : aos) s1 += o.qty;
        hft::do_not_optimize(s1);
    }
    auto t1 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) {
        for (std::uint32_t q : soa.qty) s2 += q;
        hft::do_not_optimize(s2);
    }
    auto t2 = hft::now_ns();

    const double n = double(kN) * kRounds;
    std::printf("2. total quantity over %zu orders\n", kN);
    std::printf("   AoS (64-byte structs)   : %6.2f ns/order\n", double(t1 - t0) / n);
    std::printf("   SoA (qty array only)    : %6.2f ns/order  (%s)\n", double(t2 - t1) / n,
                s1 == s2 ? "same result" : "MISMATCH");
}

int main() {
    contiguous_vs_list();
    aos_vs_soa();
    return 0;
}
