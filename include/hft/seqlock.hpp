/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-04-02
 */
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "hft/common.hpp"

namespace hft {

template <typename T>
class SeqLock {
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    static constexpr std::size_t kWords = (sizeof(T) + 7) / 8;

    alignas(kCacheLine) std::atomic<std::uint64_t> seq_{0};
    std::atomic<std::uint64_t> words_[kWords] = {};

public:
    void store(const T& v) noexcept {
        std::uint64_t tmp[kWords] = {};
        std::memcpy(tmp, &v, sizeof(T));

        const std::uint64_t s = seq_.load(std::memory_order_relaxed);
        seq_.store(s + 1);
        for (std::size_t i = 0; i < kWords; ++i)
            words_[i].store(tmp[i], std::memory_order_release);
        seq_.store(s + 2, std::memory_order_release);
    }

    T load() const noexcept {
        std::uint64_t tmp[kWords];
        std::uint64_t s0, s1;
        do {
            s0 = seq_.load(std::memory_order_acquire);
            for (std::size_t i = 0; i < kWords; ++i)
                tmp[i] = words_[i].load(std::memory_order_acquire);
            s1 = seq_.load();
        } while (s0 != s1 || (s0 & 1));

        T out;
        std::memcpy(&out, tmp, sizeof(T));
        return out;
    }
};

}
