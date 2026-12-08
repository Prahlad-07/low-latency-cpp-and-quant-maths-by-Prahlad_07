/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-04-14
 */
#pragma once

#include <atomic>

#include "hft/common.hpp"

namespace hft {

class Spinlock {
    std::atomic<bool> locked_{false};

public:
    void lock() noexcept {
        for (;;) {
            if (!locked_.exchange(true, std::memory_order_acquire)) return;
            while (locked_.load(std::memory_order_relaxed)) cpu_relax();
        }
    }

    bool try_lock() noexcept {
        return !locked_.load(std::memory_order_relaxed) &&
               !locked_.exchange(true, std::memory_order_acquire);
    }

    void unlock() noexcept { locked_.store(false, std::memory_order_release); }
};

}
