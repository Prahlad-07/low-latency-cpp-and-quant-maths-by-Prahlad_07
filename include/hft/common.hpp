/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-02-18
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace hft {

#if defined(__APPLE__) && defined(__aarch64__)
inline constexpr std::size_t kCacheLine = 128;
#else
inline constexpr std::size_t kCacheLine = 64;
#endif

inline void cpu_relax() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

template <typename T>
inline void do_not_optimize(const T& value) noexcept {
    __asm__ __volatile__("" : : "r,m"(value) : "memory");
}

constexpr bool is_pow2(std::size_t x) noexcept { return x && !(x & (x - 1)); }

}
