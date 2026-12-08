/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-06-08
 */
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory_resource>
#include <new>
#include <vector>

#include "hft/arena.hpp"
#include "hft/common.hpp"
#include "hft/inplace_vector.hpp"
#include "hft/object_pool.hpp"
#include "hft/timing.hpp"

static std::uint64_t g_allocs = 0;
void* operator new(std::size_t n) {
    ++g_allocs;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

struct AllocScope {
    std::uint64_t start = g_allocs;
    std::uint64_t count() const { return g_allocs - start; }
};

struct Order {
    std::uint64_t id;
    std::int64_t price;
    std::uint32_t qty;
    std::uint32_t flags;
};

void demo_arena() {
    static std::byte buffer[1 << 16];
    hft::Arena arena(buffer, sizeof buffer);

    AllocScope scope;
    for (int cycle = 0; cycle < 1000; ++cycle) {
        for (int i = 0; i < 100; ++i) {
            Order* o = arena.make<Order>(Order{static_cast<std::uint64_t>(i), 100, 1, 0});
            assert(o && reinterpret_cast<std::uintptr_t>(o) % alignof(Order) == 0);
        }
        arena.reset();
    }
    std::printf("1. arena : 100000 objects made, heap allocations = %llu\n",
                static_cast<unsigned long long>(scope.count()));
    assert(scope.count() == 0);
}

void demo_pool() {
    hft::ObjectPool<Order> pool(1024);

    AllocScope scope;
    Order* live[512];
    for (int round = 0; round < 1000; ++round) {
        for (int i = 0; i < 512; ++i) live[i] = pool.create(Order{static_cast<std::uint64_t>(i), 100, 1, 0});
        for (int i = 0; i < 512; ++i) pool.destroy(live[i]);
    }
    assert(scope.count() == 0 && pool.in_use() == 0);

    Order* a = pool.create(Order{1, 1, 1, 0});
    pool.destroy(a);
    Order* b = pool.create(Order{2, 2, 2, 0});
    assert(a == b);
    pool.destroy(b);
    std::printf("2. pool  : 512000 create/destroy, heap allocations = %llu\n",
                static_cast<unsigned long long>(scope.count()));
}

void demo_pmr() {
    static std::array<std::byte, 1 << 16> buffer;
    std::pmr::monotonic_buffer_resource arena(buffer.data(), buffer.size(),
                                              std::pmr::null_memory_resource());
    AllocScope scope;
    std::pmr::vector<Order> orders(&arena);
    orders.reserve(1000);
    for (std::uint64_t i = 0; i < 1000; ++i) orders.push_back(Order{i, 100, 1, 0});
    std::printf("3. pmr   : vector of %zu orders, heap allocations = %llu\n", orders.size(),
                static_cast<unsigned long long>(scope.count()));
    assert(scope.count() == 0);
}

void demo_inplace_vector() {
    AllocScope scope;
    hft::InplaceVector<Order, 8> fills;
    for (std::uint64_t i = 0; i < 10; ++i) fills.push_back(Order{i, 100, 1, 0});
    assert(fills.size() == 8 && fills.full());
    fills.swap_and_pop(0);
    assert(fills.size() == 7 && fills[0].id == 7);
    std::printf("4. inplace_vector: size=%zu, heap allocations = %llu\n", fills.size(),
                static_cast<unsigned long long>(scope.count()));
    assert(scope.count() == 0);
}

void bench() {
    constexpr int kBatch = 256;
    constexpr int kRounds = 20000;
    hft::ObjectPool<Order> pool(kBatch);
    Order* live[kBatch];

    auto t0 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) {
        for (int i = 0; i < kBatch; ++i) live[i] = new Order{static_cast<std::uint64_t>(i), 100, 1, 0};
        hft::do_not_optimize(live[0]);
        for (int i = 0; i < kBatch; ++i) delete live[i];
    }
    auto t1 = hft::now_ns();
    for (int r = 0; r < kRounds; ++r) {
        for (int i = 0; i < kBatch; ++i) live[i] = pool.create(Order{static_cast<std::uint64_t>(i), 100, 1, 0});
        hft::do_not_optimize(live[0]);
        for (int i = 0; i < kBatch; ++i) pool.destroy(live[i]);
    }
    auto t2 = hft::now_ns();

    const double n = double(kBatch) * kRounds;
    std::printf("5. alloc+free pair: new/delete %.1f ns | pool %.1f ns\n",
                double(t1 - t0) / n, double(t2 - t1) / n);
    std::printf("   (the average hides the real problem: malloc's worst case is unbounded)\n");
}

int main() {
    demo_arena();
    demo_pool();
    demo_pmr();
    demo_inplace_vector();
    bench();
    return 0;
}
