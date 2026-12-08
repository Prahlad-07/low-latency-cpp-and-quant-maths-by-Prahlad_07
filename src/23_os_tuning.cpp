/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-08-22
 */
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include <sys/mman.h>
#include <unistd.h>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

#include "hft/common.hpp"
#include "hft/timing.hpp"

bool pin_to_core([[maybe_unused]] int core) noexcept {
#if defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(core, &set);
    return pthread_setaffinity_np(pthread_self(), sizeof set, &set) == 0;
#else
    return false;
#endif
}

bool set_realtime([[maybe_unused]] int priority) noexcept {
#if defined(__linux__)
    sched_param p{};
    p.sched_priority = priority;
    return sched_setscheduler(0, SCHED_FIFO, &p) == 0;
#else
    return false;
#endif
}

bool lock_memory() noexcept {
#if defined(__linux__)
    return mlockall(MCL_CURRENT | MCL_FUTURE) == 0;
#else
    return false;
#endif
}

void prefault(void* mem, std::size_t bytes) noexcept {
    const auto page = static_cast<std::size_t>(::sysconf(_SC_PAGESIZE));
    auto* p = static_cast<volatile unsigned char*>(mem);
    for (std::size_t i = 0; i < bytes; i += page) p[i] = 0;
}

void* alloc_pages(std::size_t bytes, bool huge) noexcept {
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#if defined(__linux__)
    flags |= MAP_POPULATE;
    if (huge) flags |= MAP_HUGETLB;
#else
    (void)huge;
#endif
    void* p = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, flags, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}

void page_fault_cost() {
    constexpr std::size_t kBytes = 64u << 20;
    const auto page = static_cast<std::size_t>(::sysconf(_SC_PAGESIZE));
    const std::size_t pages = kBytes / page;

    void* mem = ::mmap(nullptr, kBytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) {
        std::printf("1. mmap failed, skipping\n");
        return;
    }
    const auto t0 = hft::now_ns();
    prefault(mem, kBytes);
    const auto t1 = hft::now_ns();
    prefault(mem, kBytes);
    const auto t2 = hft::now_ns();
    ::munmap(mem, kBytes);

    std::printf("1. touching %zu pages of %zu bytes:\n", pages, page);
    std::printf("   first touch  (page faults): %7.1f ns/page\n", double(t1 - t0) / double(pages));
    std::printf("   second touch (mapped)     : %7.1f ns/page\n", double(t2 - t1) / double(pages));
    std::printf("   -> pre-fault at startup, or the first order of the day pays for it\n");
}

hft::LatencyHistogram measure_jitter(int samples) {
    hft::LatencyHistogram h;
    std::uint64_t prev = hft::now_ns();
    for (int i = 0; i < samples; ++i) {
        const std::uint64_t now = hft::now_ns();
        h.record(now - prev);
        prev = now;
    }
    return h;
}

int main() {
    page_fault_cost();

    constexpr int kSamples = 3'000'000;
    std::printf("2. jitter of a busy loop (gap between consecutive clock reads)\n");
    measure_jitter(kSamples).print("   default thread");

    const unsigned cores = std::thread::hardware_concurrency();
    const int core = cores > 1 ? static_cast<int>(cores) - 1 : 0;
    const bool pinned = pin_to_core(core);
    const bool rt = set_realtime(80);
    const bool locked = lock_memory();
    std::printf("   pin to core %d: %s | SCHED_FIFO: %s | mlockall: %s\n", core,
                pinned ? "ok" : "not applied", rt ? "ok" : "not applied (needs root)",
                locked ? "ok" : "not applied");
    measure_jitter(kSamples).print("   tuned thread");
    std::printf("   on a box with isolcpus + nohz_full the max drops from ms to a few us\n");

    if (void* huge = alloc_pages(2u << 20, true)) {
        std::printf("3. got a 2 MB mapping (huge page on Linux when reserved)\n");
        ::munmap(huge, 2u << 20);
    } else {
        std::printf("3. no huge pages reserved on this machine (expected on a laptop)\n");
    }
    return 0;
}
