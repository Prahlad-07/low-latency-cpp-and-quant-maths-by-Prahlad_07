/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-03-08
 */
#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <utility>

namespace hft {

template <typename T, std::size_t N>
class InplaceVector {
    alignas(T) unsigned char storage_[N * sizeof(T)];
    std::size_t size_ = 0;

    T* ptr(std::size_t i) noexcept { return std::launder(reinterpret_cast<T*>(storage_)) + i; }
    const T* ptr(std::size_t i) const noexcept {
        return std::launder(reinterpret_cast<const T*>(storage_)) + i;
    }

public:
    InplaceVector() noexcept {}
    ~InplaceVector() { clear(); }

    InplaceVector(const InplaceVector&) = delete;
    InplaceVector& operator=(const InplaceVector&) = delete;

    template <typename... Args>
    T* emplace_back(Args&&... args) {
        if (size_ == N) return nullptr;
        T* p = ::new (static_cast<void*>(storage_ + size_ * sizeof(T))) T(std::forward<Args>(args)...);
        ++size_;
        return p;
    }
    bool push_back(const T& v) { return emplace_back(v) != nullptr; }
    bool push_back(T&& v) { return emplace_back(std::move(v)) != nullptr; }

    void pop_back() noexcept { std::destroy_at(ptr(--size_)); }

    void swap_and_pop(std::size_t i) noexcept {
        if (i != size_ - 1) *ptr(i) = std::move(*ptr(size_ - 1));
        pop_back();
    }

    void clear() noexcept {
        std::destroy_n(ptr(0), size_);
        size_ = 0;
    }

    T& operator[](std::size_t i) noexcept { return *ptr(i); }
    const T& operator[](std::size_t i) const noexcept { return *ptr(i); }
    T& back() noexcept { return *ptr(size_ - 1); }

    T* begin() noexcept { return ptr(0); }
    T* end() noexcept { return ptr(size_); }
    const T* begin() const noexcept { return ptr(0); }
    const T* end() const noexcept { return ptr(size_); }

    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    bool full() const noexcept { return size_ == N; }
    static constexpr std::size_t capacity() noexcept { return N; }
};

}
