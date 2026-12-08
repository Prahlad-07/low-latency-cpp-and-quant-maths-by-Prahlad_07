/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-03-14
 */
#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <utility>

namespace hft {

template <typename T>
class ObjectPool {
    union Slot {
        Slot* next;
        alignas(T) unsigned char storage[sizeof(T)];
    };

    std::unique_ptr<Slot[]> slots_;
    Slot* free_ = nullptr;
    std::size_t capacity_;
    std::size_t in_use_ = 0;

public:
    explicit ObjectPool(std::size_t capacity)
        : slots_(new Slot[capacity]), capacity_(capacity) {
        for (std::size_t i = capacity; i-- > 0;) {
            slots_[i].next = free_;
            free_ = &slots_[i];
        }
    }

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;

    template <typename... Args>
    T* create(Args&&... args) {
        if (!free_) return nullptr;
        Slot* s = free_;
        free_ = s->next;
        ++in_use_;
        return ::new (static_cast<void*>(s->storage)) T(std::forward<Args>(args)...);
    }

    void destroy(T* p) noexcept {
        p->~T();
        auto* s = reinterpret_cast<Slot*>(p);
        s->next = free_;
        free_ = s;
        --in_use_;
    }

    std::size_t capacity() const noexcept { return capacity_; }
    std::size_t in_use() const noexcept { return in_use_; }
};

}
