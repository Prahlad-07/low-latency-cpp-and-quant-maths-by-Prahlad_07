/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-10
 */
#include <cassert>
#include <cstdio>
#include <memory>

#include "hft/common.hpp"
#include "hft/smart_ptr.hpp"
#include "hft/timing.hpp"

struct Probe {
    static inline int alive = 0;
    int value;
    explicit Probe(int v) : value(v) { ++alive; }
    ~Probe() { --alive; }
};

struct FileCloser {
    void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};

void demo_unique() {
    static_assert(sizeof(hft::UniquePtr<Probe>) == sizeof(Probe*));
    static_assert(sizeof(hft::UniquePtr<std::FILE, FileCloser>) == sizeof(void*));
    static_assert(sizeof(std::unique_ptr<std::FILE, int (*)(std::FILE*)>) == 2 * sizeof(void*));

    {
        auto p = hft::MakeUnique<Probe>(7);
        assert(Probe::alive == 1 && p->value == 7);
        hft::UniquePtr<Probe> q = std::move(p);
        assert(!p && q);
    }
    assert(Probe::alive == 0);

    hft::UniquePtr<std::FILE, FileCloser> f(std::tmpfile());
    std::printf("unique : sizeof == %zu bytes (same as a raw pointer)\n", sizeof(hft::UniquePtr<Probe>));
}

void demo_shared_weak() {
    static_assert(sizeof(hft::SharedPtr<Probe>) == 2 * sizeof(void*));

    hft::WeakPtr<Probe> weak;
    {
        auto a = hft::MakeShared<Probe>(42);
        auto b = a;
        assert(a.use_count() == 2);

        weak = a;
        if (auto locked = weak.lock()) assert(locked->value == 42 && a.use_count() == 3);
        assert(a.use_count() == 2);
    }
    assert(Probe::alive == 0);
    assert(weak.expired() && !weak.lock());
    std::printf("shared : sizeof == %zu bytes, object destroyed, weak expired\n",
                sizeof(hft::SharedPtr<Probe>));
}

[[gnu::noinline]] int use_by_value(std::shared_ptr<Probe> p) { return p->value; }
[[gnu::noinline]] int use_by_ref(const std::shared_ptr<Probe>& p) { return p->value; }
[[gnu::noinline]] int use_raw(const Probe& p) { return p.value; }

void bench_copy_cost() {
    constexpr int kIters = 5'000'000;
    auto sp = std::make_shared<Probe>(1);
    long sum = 0;

    auto t0 = hft::now_ns();
    for (int i = 0; i < kIters; ++i) sum += use_by_value(sp);
    auto t1 = hft::now_ns();
    for (int i = 0; i < kIters; ++i) sum += use_by_ref(sp);
    auto t2 = hft::now_ns();
    for (int i = 0; i < kIters; ++i) sum += use_raw(*sp);
    auto t3 = hft::now_ns();
    hft::do_not_optimize(sum);

    std::printf("call cost: by value %.2f ns | by const& %.2f ns | raw ref %.2f ns\n",
                double(t1 - t0) / kIters, double(t2 - t1) / kIters, double(t3 - t2) / kIters);
    std::printf("  -> on the hot path pass T& / T*; decide ownership once, at startup\n");
}

int main() {
    demo_unique();
    demo_shared_weak();
    bench_copy_cost();
    return 0;
}
