/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-02-22
 */
#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace hft {

template <typename K, typename V>
class FlatHashMap {
    static_assert(std::is_integral_v<K>, "key must be an integer type");

    struct Slot {
        K key{};
        V val{};
        bool used = false;
    };

    std::vector<Slot> slots_;
    std::size_t mask_;
    int shift_;
    std::size_t size_ = 0;
    std::size_t max_size_;

    std::size_t home(K k) const noexcept {
        return static_cast<std::size_t>(
            (static_cast<std::uint64_t>(k) * 0x9E3779B97F4A7C15ull) >> shift_);
    }

public:
    explicit FlatHashMap(std::size_t max_elements)
        : slots_(std::bit_ceil(std::max<std::size_t>(max_elements * 2, 16))),
          mask_(slots_.size() - 1),
          shift_(64 - std::countr_zero(slots_.size())),
          max_size_(max_elements) {}

    V* find(K k) noexcept {
        for (std::size_t i = home(k);; i = (i + 1) & mask_) {
            Slot& s = slots_[i];
            if (!s.used) return nullptr;
            if (s.key == k) return &s.val;
        }
    }
    const V* find(K k) const noexcept { return const_cast<FlatHashMap*>(this)->find(k); }
    bool contains(K k) const noexcept { return find(k) != nullptr; }

    bool insert(K k, const V& v) noexcept {
        if (size_ >= max_size_) return false;
        for (std::size_t i = home(k);; i = (i + 1) & mask_) {
            Slot& s = slots_[i];
            if (!s.used) {
                s.key = k;
                s.val = v;
                s.used = true;
                ++size_;
                return true;
            }
            if (s.key == k) return false;
        }
    }

    bool erase(K k) noexcept {
        std::size_t i = home(k);
        for (;; i = (i + 1) & mask_) {
            if (!slots_[i].used) return false;
            if (slots_[i].key == k) break;
        }
        for (std::size_t j = (i + 1) & mask_; slots_[j].used; j = (j + 1) & mask_) {
            const std::size_t h = home(slots_[j].key);
            if (((j - h) & mask_) >= ((j - i) & mask_)) {
                slots_[i] = slots_[j];
                i = j;
            }
        }
        slots_[i].used = false;
        --size_;
        return true;
    }

    std::size_t size() const noexcept { return size_; }
    std::size_t max_size() const noexcept { return max_size_; }
};

}
