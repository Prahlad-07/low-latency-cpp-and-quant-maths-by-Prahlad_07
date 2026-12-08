/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-02-13
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>

namespace hft {

class Arena {
    std::byte* begin_;
    std::byte* cur_;
    std::byte* end_;

public:
    Arena(std::byte* buffer, std::size_t size) noexcept
        : begin_(buffer), cur_(buffer), end_(buffer + size) {}

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    void* allocate(std::size_t n, std::size_t align = alignof(std::max_align_t)) noexcept {
        const auto aligned = (reinterpret_cast<std::uintptr_t>(cur_) + align - 1) & ~(align - 1);
        auto* p = reinterpret_cast<std::byte*>(aligned);
        if (p + n > end_) return nullptr;
        cur_ = p + n;
        return p;
    }

    template <typename T, typename... Args>
    T* make(Args&&... args) {
        void* p = allocate(sizeof(T), alignof(T));
        return p ? ::new (p) T(std::forward<Args>(args)...) : nullptr;
    }

    void reset() noexcept { cur_ = begin_; }

    std::size_t used() const noexcept { return static_cast<std::size_t>(cur_ - begin_); }
    std::size_t capacity() const noexcept { return static_cast<std::size_t>(end_ - begin_); }
};

}
