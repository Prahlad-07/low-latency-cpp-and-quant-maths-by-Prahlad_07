/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-04-07
 */
#pragma once

#include <atomic>
#include <cstddef>
#include <new>
#include <utility>

namespace hft {

template <typename T>
struct DefaultDelete {
    void operator()(T* p) const noexcept { delete p; }
};

template <typename T, typename Deleter = DefaultDelete<T>>
class UniquePtr {
    T* ptr_ = nullptr;
    [[no_unique_address]] Deleter del_{};

public:
    constexpr UniquePtr() noexcept = default;
    explicit UniquePtr(T* p) noexcept : ptr_(p) {}
    UniquePtr(T* p, Deleter d) noexcept : ptr_(p), del_(std::move(d)) {}

    UniquePtr(const UniquePtr&) = delete;
    UniquePtr& operator=(const UniquePtr&) = delete;

    UniquePtr(UniquePtr&& o) noexcept : ptr_(o.release()), del_(std::move(o.del_)) {}
    UniquePtr& operator=(UniquePtr&& o) noexcept {
        if (this != &o) {
            reset(o.release());
            del_ = std::move(o.del_);
        }
        return *this;
    }

    ~UniquePtr() { reset(); }

    T* release() noexcept { return std::exchange(ptr_, nullptr); }
    void reset(T* p = nullptr) noexcept {
        T* old = std::exchange(ptr_, p);
        if (old) del_(old);
    }

    T* get() const noexcept { return ptr_; }
    T& operator*() const noexcept { return *ptr_; }
    T* operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }
};

template <typename T, typename... Args>
UniquePtr<T> MakeUnique(Args&&... args) {
    return UniquePtr<T>(new T(std::forward<Args>(args)...));
}

namespace detail {

struct ControlBlock {
    std::atomic<long> strong{1};
    std::atomic<long> weak{1};

    virtual void destroy_object() noexcept = 0;
    virtual void destroy_self() noexcept = 0;

    void add_strong() noexcept { strong.fetch_add(1, std::memory_order_relaxed); }
    void add_weak() noexcept { weak.fetch_add(1, std::memory_order_relaxed); }

    void release_strong() noexcept {
        if (strong.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            destroy_object();
            release_weak();
        }
    }
    void release_weak() noexcept {
        if (weak.fetch_sub(1, std::memory_order_acq_rel) == 1) destroy_self();
    }

    bool try_add_strong() noexcept {
        long s = strong.load(std::memory_order_relaxed);
        while (s != 0) {
            if (strong.compare_exchange_weak(s, s + 1, std::memory_order_acq_rel,
                                             std::memory_order_relaxed))
                return true;
        }
        return false;
    }

protected:
    ~ControlBlock() = default;
};

template <typename T>
struct PtrBlock final : ControlBlock {
    T* p;
    explicit PtrBlock(T* q) noexcept : p(q) {}
    void destroy_object() noexcept override { delete p; }
    void destroy_self() noexcept override { delete this; }
};

template <typename T>
struct InplaceBlock final : ControlBlock {
    alignas(T) unsigned char storage[sizeof(T)];

    template <typename... Args>
    explicit InplaceBlock(Args&&... args) {
        ::new (static_cast<void*>(storage)) T(std::forward<Args>(args)...);
    }
    T* object() noexcept { return std::launder(reinterpret_cast<T*>(storage)); }
    void destroy_object() noexcept override { object()->~T(); }
    void destroy_self() noexcept override { delete this; }
};

}

template <typename T>
class WeakPtr;

template <typename T>
class SharedPtr {
    T* ptr_ = nullptr;
    detail::ControlBlock* cb_ = nullptr;

    SharedPtr(T* p, detail::ControlBlock* cb) noexcept : ptr_(p), cb_(cb) {}

    template <typename U, typename... Args>
    friend SharedPtr<U> MakeShared(Args&&... args);
    friend class WeakPtr<T>;

public:
    constexpr SharedPtr() noexcept = default;
    explicit SharedPtr(T* p) : ptr_(p), cb_(p ? new detail::PtrBlock<T>(p) : nullptr) {}

    SharedPtr(const SharedPtr& o) noexcept : ptr_(o.ptr_), cb_(o.cb_) {
        if (cb_) cb_->add_strong();
    }
    SharedPtr(SharedPtr&& o) noexcept
        : ptr_(std::exchange(o.ptr_, nullptr)), cb_(std::exchange(o.cb_, nullptr)) {}

    SharedPtr& operator=(SharedPtr o) noexcept {
        swap(o);
        return *this;
    }

    ~SharedPtr() {
        if (cb_) cb_->release_strong();
    }

    void swap(SharedPtr& o) noexcept {
        std::swap(ptr_, o.ptr_);
        std::swap(cb_, o.cb_);
    }
    void reset() noexcept { SharedPtr().swap(*this); }

    T* get() const noexcept { return ptr_; }
    T& operator*() const noexcept { return *ptr_; }
    T* operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }
    long use_count() const noexcept {
        return cb_ ? cb_->strong.load(std::memory_order_relaxed) : 0;
    }
};

template <typename T, typename... Args>
SharedPtr<T> MakeShared(Args&&... args) {
    auto* block = new detail::InplaceBlock<T>(std::forward<Args>(args)...);
    return SharedPtr<T>(block->object(), block);
}

template <typename T>
class WeakPtr {
    T* ptr_ = nullptr;
    detail::ControlBlock* cb_ = nullptr;

public:
    constexpr WeakPtr() noexcept = default;
    WeakPtr(const SharedPtr<T>& s) noexcept : ptr_(s.ptr_), cb_(s.cb_) {
        if (cb_) cb_->add_weak();
    }
    WeakPtr(const WeakPtr& o) noexcept : ptr_(o.ptr_), cb_(o.cb_) {
        if (cb_) cb_->add_weak();
    }
    WeakPtr(WeakPtr&& o) noexcept
        : ptr_(std::exchange(o.ptr_, nullptr)), cb_(std::exchange(o.cb_, nullptr)) {}
    WeakPtr& operator=(WeakPtr o) noexcept {
        std::swap(ptr_, o.ptr_);
        std::swap(cb_, o.cb_);
        return *this;
    }
    ~WeakPtr() {
        if (cb_) cb_->release_weak();
    }

    bool expired() const noexcept {
        return !cb_ || cb_->strong.load(std::memory_order_relaxed) == 0;
    }

    SharedPtr<T> lock() const noexcept {
        if (cb_ && cb_->try_add_strong()) return SharedPtr<T>(ptr_, cb_);
        return SharedPtr<T>();
    }
};

}
