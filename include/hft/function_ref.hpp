/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-02-28
 */
#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace hft {

template <typename Signature>
class FunctionRef;

template <typename R, typename... Args>
class FunctionRef<R(Args...)> {
    void* obj_;
    R (*call_)(void*, Args...);

public:
    template <typename F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, FunctionRef> &&
                 std::is_object_v<std::remove_reference_t<F>> &&
                 std::is_invocable_r_v<R, F&, Args...>)
    FunctionRef(F&& f) noexcept
        : obj_(const_cast<void*>(static_cast<const void*>(std::addressof(f)))),
          call_([](void* o, Args... args) -> R {
              return (*static_cast<std::remove_reference_t<F>*>(o))(std::forward<Args>(args)...);
          }) {}

    R operator()(Args... args) const { return call_(obj_, std::forward<Args>(args)...); }
};

template <typename Signature, std::size_t Capacity = 48>
class SmallFunction;

template <typename R, typename... Args, std::size_t Capacity>
class SmallFunction<R(Args...), Capacity> {
    alignas(std::max_align_t) unsigned char buf_[Capacity];

    R (*invoke_)(void*, Args&&...) = nullptr;
    void (*move_)(void* dst, void* src) noexcept = nullptr;
    void (*destroy_)(void*) noexcept = nullptr;

    void steal(SmallFunction& o) noexcept {
        if (!o.invoke_) return;
        o.move_(buf_, o.buf_);
        invoke_ = o.invoke_;
        move_ = o.move_;
        destroy_ = o.destroy_;
        o.reset();
    }

public:
    SmallFunction() noexcept = default;

    template <typename F, typename D = std::decay_t<F>>
        requires(!std::is_same_v<D, SmallFunction> && std::is_invocable_r_v<R, D&, Args...>)
    SmallFunction(F&& f) {
        static_assert(sizeof(D) <= Capacity, "callable does not fit: raise Capacity");
        static_assert(alignof(D) <= alignof(std::max_align_t));
        static_assert(std::is_nothrow_move_constructible_v<D>);

        ::new (static_cast<void*>(buf_)) D(std::forward<F>(f));
        invoke_ = [](void* p, Args&&... a) -> R {
            return (*static_cast<D*>(p))(std::forward<Args>(a)...);
        };
        move_ = [](void* dst, void* src) noexcept {
            ::new (dst) D(std::move(*static_cast<D*>(src)));
        };
        destroy_ = [](void* p) noexcept { static_cast<D*>(p)->~D(); };
    }

    SmallFunction(SmallFunction&& o) noexcept { steal(o); }
    SmallFunction& operator=(SmallFunction&& o) noexcept {
        if (this != &o) {
            reset();
            steal(o);
        }
        return *this;
    }
    SmallFunction(const SmallFunction&) = delete;
    SmallFunction& operator=(const SmallFunction&) = delete;
    ~SmallFunction() { reset(); }

    void reset() noexcept {
        if (destroy_) destroy_(buf_);
        invoke_ = nullptr;
        move_ = nullptr;
        destroy_ = nullptr;
    }

    explicit operator bool() const noexcept { return invoke_ != nullptr; }

    R operator()(Args... args) { return invoke_(buf_, std::forward<Args>(args)...); }
};

}
