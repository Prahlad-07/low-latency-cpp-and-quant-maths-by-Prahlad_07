/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-03-11
 */
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>

#include "hft/common.hpp"

namespace hft {

template <typename T>
class MpmcQueue {
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");

    struct Cell {
        std::atomic<std::size_t> seq;
        T data;
    };

    std::unique_ptr<Cell[]> buf_;
    std::size_t mask_;
    alignas(kCacheLine) std::atomic<std::size_t> enq_{0};
    alignas(kCacheLine) std::atomic<std::size_t> deq_{0};

public:
    explicit MpmcQueue(std::size_t capacity_pow2)
        : buf_(new Cell[capacity_pow2]), mask_(capacity_pow2 - 1) {
        for (std::size_t i = 0; i < capacity_pow2; ++i)
            buf_[i].seq.store(i, std::memory_order_relaxed);
    }

    MpmcQueue(const MpmcQueue&) = delete;
    MpmcQueue& operator=(const MpmcQueue&) = delete;

    bool push(const T& v) noexcept {
        std::size_t pos = enq_.load(std::memory_order_relaxed);
        for (;;) {
            Cell& c = buf_[pos & mask_];
            const std::size_t seq = c.seq.load(std::memory_order_acquire);
            const auto diff = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos);
            if (diff == 0) {
                if (enq_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    c.data = v;
                    c.seq.store(pos + 1, std::memory_order_release);
                    return true;
                }
            } else if (diff < 0) {
                return false;
            } else {
                pos = enq_.load(std::memory_order_relaxed);
            }
        }
    }

    bool pop(T& out) noexcept {
        std::size_t pos = deq_.load(std::memory_order_relaxed);
        for (;;) {
            Cell& c = buf_[pos & mask_];
            const std::size_t seq = c.seq.load(std::memory_order_acquire);
            const auto diff = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos + 1);
            if (diff == 0) {
                if (deq_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    out = c.data;
                    c.seq.store(pos + mask_ + 1, std::memory_order_release);
                    return true;
                }
            } else if (diff < 0) {
                return false;
            } else {
                pos = deq_.load(std::memory_order_relaxed);
            }
        }
    }
};

}
