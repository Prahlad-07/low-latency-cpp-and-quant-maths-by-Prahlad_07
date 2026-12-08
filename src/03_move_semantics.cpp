/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-04
 */
#include <cassert>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

struct Counts {
    int ctor = 0, copy = 0, move = 0;
    void reset() { *this = {}; }
};

template <bool NoexceptMove>
struct Tracer {
    static inline Counts c;
    Tracer() { ++c.ctor; }
    Tracer(const Tracer&) { ++c.copy; }
    Tracer(Tracer&&) noexcept(NoexceptMove) { ++c.move; }
    Tracer& operator=(const Tracer&) { ++c.copy; return *this; }
    Tracer& operator=(Tracer&&) noexcept(NoexceptMove) { ++c.move; return *this; }
};
using T = Tracer<true>;

void demo_move_is_a_cast() {
    T::c.reset();
    T a;
    T&& r = std::move(a);
    (void)r;
    assert(T::c.move == 0);

    T b = std::move(a);
    (void)b;
    assert(T::c.move == 1);
    std::printf("1. std::move alone: 0 moves. Constructing from it: 1 move.\n");
}

const char* which(const T&) { return "lvalue overload"; }
const char* which(T&&) { return "rvalue overload"; }

void take(T&& x) {
    std::printf("2. inside take(T&& x): which(x) -> %s\n", which(x));
    std::printf("                       which(std::move(x)) -> %s\n", which(std::move(x)));
}

template <typename U>
const char* forwarder(U&& u) { return which(std::forward<U>(u)); }

void demo_forwarding() {
    T a;
    std::printf("3. forwarder(a)   -> %s\n", forwarder(a));
    std::printf("   forwarder(T{}) -> %s\n", forwarder(T{}));
}

T make_prvalue() { return T{}; }
T make_named() { T t; return t; }
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpessimizing-move"
T make_pessimised() { T t; return std::move(t); }
#pragma GCC diagnostic pop

void demo_elision() {
    T::c.reset();
    T a = make_prvalue();
    (void)a;
    std::printf("4. return T{}            : copies=%d moves=%d\n", T::c.copy, T::c.move);

    T::c.reset();
    T b = make_named();
    (void)b;
    std::printf("   return local          : copies=%d moves=%d\n", T::c.copy, T::c.move);

    T::c.reset();
    T d = make_pessimised();
    (void)d;
    std::printf("   return std::move(local): copies=%d moves=%d  <- never write this\n",
                T::c.copy, T::c.move);
}

template <bool NoexceptMove>
void grow_vector(const char* label) {
    using X = Tracer<NoexceptMove>;
    std::vector<X> v;
    v.reserve(4);
    for (int i = 0; i < 4; ++i) v.emplace_back();
    X::c.reset();
    v.emplace_back();
    std::printf("   %-22s: copies=%d moves=%d\n", label, X::c.copy, X::c.move);
}

void demo_noexcept() {
    std::printf("5. vector reallocation of 4 elements\n");
    grow_vector<true>("noexcept move");
    grow_vector<false>("move may throw");
    static_assert(std::is_nothrow_move_constructible_v<Tracer<true>>);
    static_assert(!std::is_nothrow_move_constructible_v<Tracer<false>>);
}

void demo_const_move() {
    T::c.reset();
    const T a;
    T b = std::move(a);
    (void)b;
    std::printf("6. std::move(const obj)  : copies=%d moves=%d\n", T::c.copy, T::c.move);
    assert(T::c.copy == 1 && T::c.move == 0);
}

class Session {
    std::string name_;
public:
    void set_name(std::string n) noexcept { name_ = std::move(n); }
    const std::string& name() const noexcept { return name_; }
};

int main() {
    demo_move_is_a_cast();
    take(T{});
    demo_forwarding();
    demo_elision();
    demo_noexcept();
    demo_const_move();

    Session s;
    std::string n = "order-gateway-primary-session";
    s.set_name(n);
    s.set_name(std::move(n));
    std::printf("7. session name = %s\n", s.name().c_str());
    return 0;
}
