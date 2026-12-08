/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-06-02
 */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>

#include "hft/common.hpp"
#include "hft/function_ref.hpp"
#include "hft/timing.hpp"

static std::uint64_t g_allocs = 0;
void* operator new(std::size_t n) {
    ++g_allocs;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

template <typename F>
[[gnu::noinline]] std::int64_t run_template(int n, F&& f) {
    std::int64_t s = 0;
    for (int i = 0; i < n; ++i) s += f(i);
    return s;
}
[[gnu::noinline]] std::int64_t run_ref(int n, hft::FunctionRef<std::int64_t(int)> f) {
    std::int64_t s = 0;
    for (int i = 0; i < n; ++i) s += f(i);
    return s;
}
[[gnu::noinline]] std::int64_t run_small(int n, hft::SmallFunction<std::int64_t(int), 64>& f) {
    std::int64_t s = 0;
    for (int i = 0; i < n; ++i) s += f(i);
    return s;
}
[[gnu::noinline]] std::int64_t run_std(int n, const std::function<std::int64_t(int)>& f) {
    std::int64_t s = 0;
    for (int i = 0; i < n; ++i) s += f(i);
    return s;
}

int main() {
    constexpr int kIters = 20'000'000;

    std::int64_t a = 3, b = 5, c = 7, d = 11, e = 13;
    hft::do_not_optimize(a);
    auto big = [a, b, c, d, e](int x) -> std::int64_t { return (x & 1) * a + b + c + d + e; };
    std::printf("sizeof(lambda)=%zu  FunctionRef=%zu  SmallFunction<64>=%zu  std::function=%zu\n",
                sizeof(big), sizeof(hft::FunctionRef<std::int64_t(int)>),
                sizeof(hft::SmallFunction<std::int64_t(int), 64>), sizeof(std::function<std::int64_t(int)>));

    std::uint64_t before = g_allocs;
    hft::FunctionRef<std::int64_t(int)> ref(big);
    const std::uint64_t ref_allocs = g_allocs - before;

    before = g_allocs;
    hft::SmallFunction<std::int64_t(int), 64> small(big);
    const std::uint64_t small_allocs = g_allocs - before;

    before = g_allocs;
    std::function<std::int64_t(int)> stdfn(big);
    const std::uint64_t std_allocs = g_allocs - before;

    std::printf("heap allocations: FunctionRef=%llu SmallFunction=%llu std::function=%llu\n",
                static_cast<unsigned long long>(ref_allocs), static_cast<unsigned long long>(small_allocs),
                static_cast<unsigned long long>(std_allocs));

    auto t0 = hft::now_ns();
    const auto r1 = run_template(kIters, big);
    auto t1 = hft::now_ns();
    const auto r2 = run_ref(kIters, ref);
    auto t2 = hft::now_ns();
    const auto r3 = run_small(kIters, small);
    auto t3 = hft::now_ns();
    const auto r4 = run_std(kIters, stdfn);
    auto t4 = hft::now_ns();

    std::printf("template param : %.2f ns/call\n", double(t1 - t0) / kIters);
    std::printf("FunctionRef    : %.2f ns/call\n", double(t2 - t1) / kIters);
    std::printf("SmallFunction  : %.2f ns/call\n", double(t3 - t2) / kIters);
    std::printf("std::function  : %.2f ns/call\n", double(t4 - t3) / kIters);

    hft::SmallFunction<std::int64_t(int), 64> moved = std::move(small);
    const bool ok = (r1 == r2 && r2 == r3 && r3 == r4) && !small && moved && moved(2) == b + c + d + e &&
                    ref_allocs == 0 && small_allocs == 0;
    return ok ? 0 : 1;
}
