<!--
  Advanced C++ for HFT / Low-Latency : Revision Notes
  Author   : prahlad_07
  Worked on: 11 Jan 2025 | 02 Mar 2025 | 19 Apr 2025 | 07 Jun 2025 | 23 Aug 2025 | 12 Oct 2025 | 28 Dec 2025
  Note     : long-running notes, built up and revised over many months. Still growing.
-->

# Advanced C++ for HFT and Low-Latency Systems

Revision notes. No basics (loops, functions, OOP) here. Only what a low-latency C++ developer is expected to know cold.

**How to revise from this file**

1. Each section has: the idea, why it matters for latency, code, and **Trap** lines (things interviewers catch people on).
2. Section 19 is a rapid-fire question bank. Cover the answers and test yourself.
3. Section 20 is the list of things to build by hand. Reading is not enough; build them.
4. Section 21 is a tick-box tracker.

---

## Table of Contents

| # | Topic | # | Topic |
|---|-------|---|-------|
| 0 | [Latency mindset and numbers](#0-latency-mindset-and-numbers) | 11 | [STL internals and container choice](#11-stl-internals-and-container-choice) |
| 1 | [Compilation, linking and compiler optimisation](#1-compilation-linking-and-compiler-optimisation) | 12 | [Linux and OS tuning](#12-linux-and-os-tuning) |
| 2 | [Object model and memory layout](#2-object-model-and-memory-layout) | 13 | [Networking and market connectivity](#13-networking-and-market-connectivity) |
| 3 | [Value categories and move semantics](#3-value-categories-and-move-semantics) | 14 | [Measurement, benchmarking and profiling](#14-measurement-benchmarking-and-profiling) |
| 4 | [RAII, smart pointers and exceptions](#4-raii-smart-pointers-and-exceptions) | 15 | [HFT system design](#15-hft-system-design) |
| 5 | [Templates and compile-time programming](#5-templates-and-compile-time-programming) | 16 | [Undefined behaviour and pitfalls](#16-undefined-behaviour-and-pitfalls) |
| 6 | [Static vs dynamic polymorphism](#6-static-vs-dynamic-polymorphism) | 17 | [Modern C++ feature map](#17-modern-c-feature-map) |
| 7 | [Memory management and custom allocators](#7-memory-management-and-custom-allocators) | 18 | [Hot path rules checklist](#18-hot-path-rules-checklist) |
| 8 | [CPU architecture and cache](#8-cpu-architecture-and-cache) | 19 | [Interview question bank](#19-interview-question-bank) |
| 9 | [Concurrency and the memory model](#9-concurrency-and-the-memory-model) | 20 | [Build these by hand](#20-build-these-by-hand) |
| 10 | [Lock-free structures in code](#10-lock-free-structures-in-code) | 21 | [Revision tracker](#21-revision-tracker) |

---

## 0. Latency mindset and numbers

**Core idea:** HFT cares about **tail latency and determinism**, not average throughput. A system that takes 2 µs always beats one that takes 1 µs usually and 500 µs sometimes. Everything below serves one goal: a short, predictable **hot path**.

**Hot path** = code that runs between "market data packet arrives" and "order leaves the NIC" (**tick-to-trade**). Everything else (logging, config, startup, risk reports) is the **cold path** and can be as slow as you like.

### Numbers to know by heart (order of magnitude, modern x86 server)

| Operation | Cost |
|-----------|------|
| 1 CPU cycle at ~3-4 GHz | ~0.3 ns |
| L1 cache hit | ~1 ns (4-5 cycles) |
| L2 cache hit | ~3-4 ns (~12-14 cycles) |
| L3 cache hit | ~10-20 ns (~40-70 cycles) |
| Main memory (cache miss) | ~60-100 ns |
| Branch mispredict | ~15-20 cycles (~5 ns) |
| Integer divide (64-bit) | ~20-40 cycles on older cores, less on new |
| Uncontended `std::mutex` lock+unlock | ~15-25 ns |
| Uncontended atomic `lock`-prefixed op | ~5-6 ns (~18-20 cycles) |
| `malloc`/`free` (fast path) | ~20-100 ns, unbounded worst case |
| Syscall (minimal) | ~50-300 ns (more with CPU mitigations) |
| Minor page fault | ~0.1-1 µs |
| Context switch (direct + cache refill) | ~1-5 µs or more |
| Kernel TCP/UDP stack, one packet | several µs |
| Kernel-bypass NIC receive | well under 1 µs |
| Good software tick-to-trade | ~1-10 µs |
| FPGA tick-to-trade | tens to hundreds of ns |

**Takeaways**

- A cache miss costs about the same as 200-300 simple instructions. Memory layout beats clever code.
- A context switch or page fault destroys your latency budget. They must never happen on the hot path.
- Measure in **percentiles** (p50, p99, p99.9, max). Never quote an average.

---

## 1. Compilation, linking and compiler optimisation

### 1.1 Translation units, linkage, ODR

- Each `.cpp` after preprocessing = one **translation unit (TU)**, compiled alone into an object file. The compiler cannot inline across TUs unless the definition is visible (header) or **LTO** is on.
- **ODR (One Definition Rule):** one definition per entity per program; `inline` functions, templates and class definitions may repeat across TUs but must be token-identical. Violation = undefined behaviour with **no diagnostic required**.
- `inline` today means "multiple definitions allowed", not "please inline". The inlining decision is the optimiser's.
- **Internal linkage:** `static` or anonymous namespace. Gives the compiler freedom (it sees all callers, can inline and delete the function).
- `inline` variables (C++17) allow header-defined globals.

### 1.2 What the optimiser does for you

| Optimisation | What it does | How to help it |
|--------------|--------------|----------------|
| Inlining | Removes call overhead, unlocks every other optimisation | Definitions in headers, LTO, small functions |
| Constant propagation / folding | Computes at compile time | `constexpr`, `const`, templates params |
| Dead code elimination | Removes unused results | (this is why naive benchmarks lie) |
| Loop unrolling / vectorisation | SIMD over arrays | Contiguous data, no aliasing, simple loop bodies |
| Devirtualisation | Turns virtual call into direct call | `final`, LTO, PGO |
| Copy elision / RVO | Builds return value in caller's storage | Return by value, single return variable |
| Strength reduction | `x * 8` to shift, `x / const` to multiply | Use compile-time constants and power-of-two sizes |

**Aliasing blocks optimisation.** If two pointers may point to the same memory, the compiler must reload after every store. `__restrict` (compiler extension) or passing by value removes that doubt.

```cpp
// Compiler must assume out may alias a or b: reloads each iteration, may not vectorise.
void add(int* out, const int* a, const int* b, int n);
// Promise no aliasing:
void add(int* __restrict out, const int* __restrict a, const int* __restrict b, int n);
```

### 1.3 Flags a low-latency dev should know

| Flag | Meaning |
|------|---------|
| `-O2` / `-O3` | Standard / aggressive optimisation. `-O3` is not always faster (code bloat hurts the instruction cache). Measure. |
| `-march=native` / `-march=<cpu>` | Use every instruction set of the target CPU (AVX2, BMI2 ...). Build for the production box, not your laptop. |
| `-flto` | Link-time optimisation: cross-TU inlining and devirtualisation. |
| `-fprofile-generate` / `-fprofile-use` | **PGO**: optimise layout, inlining and branches from a real profile. Often 10-30%. |
| `-fno-exceptions`, `-fno-rtti` | Remove exception tables and RTTI. Common in HFT codebases. |
| `-ffast-math` | Breaks IEEE rules (NaN, associativity). Dangerous for pricing code; know what it does before using. |
| `-fno-omit-frame-pointer` | Keeps frame pointers so `perf` gets clean stacks. |
| `-fno-plt`, static linking | Avoid indirect jumps through the PLT for shared library calls. |

### 1.4 Hints you can give

```cpp
if (x > 0) [[likely]] { ... }            // C++20 branch hint (affects code layout)
if (__builtin_expect(err, 0)) { ... }    // GCC/Clang equivalent
[[gnu::always_inline]] inline int f();   // force inline
[[gnu::noinline]] void slow_path();      // keep cold code out of the hot function
[[gnu::cold]] void on_error();           // moved to a cold section
[[gnu::hot]]  void on_tick();
__builtin_prefetch(ptr, 0 /*read*/, 3 /*keep in all caches*/);
std::unreachable();                      // C++23: UB if reached, lets compiler drop checks
[[assume(n > 0)]];                       // C++23
```

**Trap:** `[[likely]]` does not change the CPU branch predictor. It changes **code layout** so the likely path falls through (better instruction-cache use and no taken branch).

### 1.5 Read the assembly

Use Compiler Explorer (godbolt.org) or `objdump -d -C`. You should be able to recognise: a function call that did not inline, a `lock` prefix (atomic), `cmov` (branchless select), `div`/`idiv` (slow), a vectorised loop (`ymm`/`zmm` registers), a virtual call (`call [rax + offset]`).

---

## 2. Object model and memory layout

### 2.1 Alignment, padding, sizeof

Each type has an alignment (`alignof`). Members are laid out in declaration order; padding is inserted so every member sits at a multiple of its alignment, and the struct size is rounded up to its largest alignment.

```cpp
struct Bad  { char a; double b; char c; int d; };   // 1+7pad +8 +1+3pad +4 = 24 bytes
struct Good { double b; int d; char a; char c; };   // 8 +4 +1+1 +2pad      = 16 bytes
```

**Rule:** order members largest to smallest. Check with `static_assert(sizeof(T) == N)`.

- `alignas(64) T x;` forces alignment (used to give a variable its own cache line).
- `#pragma pack(1)` / `[[gnu::packed]]` removes padding: used for **wire-format structs**. Unaligned access is fine on x86, can be slow or trap on other CPUs, and taking a reference to a packed member is dangerous.

### 2.2 Type categories that matter

| Category | Meaning | Why you care |
|----------|---------|--------------|
| Trivially copyable | Can be copied with `memcpy` | Safe to send over wire, put in shared memory, store in lock-free queues, use in `std::atomic<T>` |
| Standard layout | C-compatible layout | Layout is predictable, usable with `offsetof` |
| Trivial | Trivially copyable + trivial default ctor | No hidden init cost |
| Aggregate | No user ctors, public members | Brace init, designated initialisers (C++20) |

```cpp
static_assert(std::is_trivially_copyable_v<Order>);
static_assert(std::is_standard_layout_v<Order>);
```

### 2.3 Virtual functions: what the object looks like

- A class with virtual functions holds a hidden **vptr** (8 bytes) pointing to a per-class **vtable** (array of function pointers + RTTI pointer).
- A virtual call = load vptr, load function pointer, indirect call. Cost when predicted and cached: a few cycles. The real cost is: **it cannot be inlined**, and a cold vtable or mispredicted indirect branch costs 15-20 cycles or a cache miss.
- Multiple inheritance = multiple vptrs and `this` pointer adjustment (thunks). Virtual inheritance adds another indirection.

### 2.4 Empty Base Optimisation and `[[no_unique_address]]`

An empty class has `sizeof == 1`, but as a base class it takes 0 bytes (EBO). C++20 gives the same for members:

```cpp
template <typename T, typename Alloc>
struct Vec {
    T* data;
    [[no_unique_address]] Alloc alloc;   // 0 bytes when Alloc is stateless
};
```

This is how `std::unique_ptr<T, Deleter>` stays pointer-sized with a stateless deleter.

### 2.5 Strict aliasing and type punning

**Strict aliasing rule:** you may only access an object through its own type, a cv/signed variant, or `char` / `unsigned char` / `std::byte`. Anything else is UB, and the optimiser relies on that.

```cpp
float f = 1.0f;
uint32_t a = *reinterpret_cast<uint32_t*>(&f);  // UB
uint32_t b; std::memcpy(&b, &f, sizeof b);      // OK, compiles to one mov
uint32_t c = std::bit_cast<uint32_t>(f);        // OK, C++20, constexpr
```

**Parsing network packets:** `auto* msg = reinterpret_cast<const AddOrder*>(buf);` is what most trading code does in practice. Formally it breaks aliasing/lifetime rules. The clean options: `memcpy` into a local struct (optimised to the same loads), or `std::start_lifetime_as<T>` (C++23, compiler support still limited).

- Union type punning (write one member, read another) is UB in C++ (allowed in C).
- `std::launder` is needed to access a new object created by placement new in storage where the old pointer may not be used (const/reference members, or storage of a different type).

### 2.6 Bit tricks worth knowing

```cpp
bool   is_pow2 = x && !(x & (x - 1));
size_t idx     = i & (N - 1);                 // i % N when N is a power of two
int    lz      = std::countl_zero(x);         // C++20 <bit>
int    tz      = std::countr_zero(x);         // index of lowest set bit
int    pop     = std::popcount(x);
x &= x - 1;                                   // clear lowest set bit
uint64_t v     = std::byteswap(x);            // C++23, big-endian wire formats
```

---

## 3. Value categories and move semantics

### 3.1 Value categories

| Category | Has identity? | Can be moved from? | Example |
|----------|---------------|--------------------|---------|
| lvalue | yes | no | `x`, `*p`, `a[i]`, a named rvalue reference |
| xvalue | yes | yes | `std::move(x)`, `f()` returning `T&&` |
| prvalue | no | yes | `42`, `T{}`, `f()` returning `T` |

glvalue = lvalue or xvalue. rvalue = xvalue or prvalue.

**Trap:** a named rvalue reference is an **lvalue**. `void f(T&& x) { g(x); }` calls the lvalue overload of `g`. You need `std::move(x)`.

### 3.2 `std::move` and `std::forward`

- `std::move(x)` moves nothing. It is `static_cast<T&&>(x)`: permission to move.
- `std::forward<T>(x)` casts to rvalue **only if** the original argument was an rvalue. Used only with forwarding references.

```cpp
template <typename T>
void wrapper(T&& arg) {                 // T&& with deduced T = forwarding reference
    target(std::forward<T>(arg));       // preserves lvalue/rvalue-ness
}
```

**Reference collapsing:** `& &` → `&`, `& &&` → `&`, `&& &` → `&`, `&& &&` → `&&`. Passing an lvalue `int` deduces `T = int&`, so `T&&` collapses to `int&`.

### 3.3 Copy elision, RVO, NRVO

```cpp
Widget make()  { return Widget{}; }            // guaranteed elision since C++17 (prvalue)
Widget make2() { Widget w; fill(w); return w; } // NRVO: allowed, not guaranteed, usually done
```

- **Never** write `return std::move(local);` It disables NRVO and at best equals what the compiler does anyway (locals are implicitly moved on return).
- NRVO fails when different named objects are returned on different paths, or when returning a parameter or a member.

### 3.4 Rule of 0 / 3 / 5

- **Rule of 0:** own resources through members (`unique_ptr`, `vector`) and declare none of the special functions.
- **Rule of 5:** if you declare any of destructor / copy ctor / copy assign / move ctor / move assign, think about all five.
- Declaring a destructor or copy op **suppresses the implicit move ops**: the type silently copies instead of moving.

### 3.5 `noexcept` on move is a performance feature

`std::vector` reallocation uses `std::move_if_noexcept`: if the move constructor is not `noexcept`, elements are **copied** to keep the strong exception guarantee.

```cpp
struct Order {
    Order(Order&&) noexcept = default;
    Order& operator=(Order&&) noexcept = default;
};
static_assert(std::is_nothrow_move_constructible_v<Order>);
```

### 3.6 Other traps

- `const` objects cannot be moved: `std::move(constObj)` silently copies.
- Moved-from standard objects are "valid but unspecified". Only assign or destroy them.
- `push_back(T&&)` vs `emplace_back(args...)`: emplace constructs in place. No gain when you already hold a `T`.
- Pass sink arguments by value and move (`void set(std::string s) { s_ = std::move(s); }`) or overload on `const&` / `&&`. For small trivially-copyable types (ids, prices, `string_view`, `span`) pass **by value**: they travel in registers.

---

## 4. RAII, smart pointers and exceptions

### 4.1 RAII

Resource lifetime tied to object lifetime: acquire in constructor, release in destructor. Applies to memory, sockets, file descriptors, locks, mmap regions, huge pages. Destructors run in reverse order of construction, also during stack unwinding.

### 4.2 Smart pointer costs

| Type | Size | Cost |
|------|------|------|
| `unique_ptr<T>` | 1 pointer | Same as raw pointer in almost all cases. (ABI detail: passed by value it goes via memory, not a register, because of the non-trivial destructor.) |
| `unique_ptr<T, StatefulDeleter>` | pointer + deleter | Function-pointer deleter adds 8 bytes; a lambda/functor type deleter adds 0. |
| `shared_ptr<T>` | 2 pointers | Separate control block with **atomic** strong + weak counts. Every copy = atomic increment (`lock` prefix, ~20 cycles, far worse when several threads touch the same count: cache line ping-pong). |
| `weak_ptr<T>` | 2 pointers | `lock()` is an atomic CAS loop. |

- `make_shared` = one allocation for object + control block (better locality). Downside: memory is not released until the last `weak_ptr` dies.
- Pass `shared_ptr` by `const&`, or better pass `T&` / `T*` when the callee does not share ownership.
- **Hot path rule:** no `shared_ptr` copies. Ownership is decided at startup; the hot path uses raw pointers/references/indices into pre-allocated pools.
- `shared_ptr` control block is thread-safe; the pointed-to object is not; one `shared_ptr` instance written from two threads is a data race (use `std::atomic<std::shared_ptr<T>>`, which is typically not lock-free).

### 4.3 Exceptions

- Modern ABIs use the **zero-cost model**: no instructions on the non-throwing path, but a **throw costs microseconds** (table lookup, unwinding, possible allocation) and is non-deterministic.
- Hidden costs even without throwing: larger binaries (unwind tables), some optimisations blocked.
- HFT practice: exceptions only at startup/config, or `-fno-exceptions` entirely. On the hot path use return codes, `std::optional`, `std::expected` (C++23), or pre-validated inputs.
- `noexcept` function that throws → `std::terminate`. Destructors are implicitly `noexcept`.
- **Exception safety levels:** no-throw, strong (commit or rollback), basic (invariants hold, no leaks), none.
- **RTTI:** `dynamic_cast` walks type info and compares (can be slow, string compares across shared libraries). Avoid on the hot path.

---

## 5. Templates and compile-time programming

**Why it matters:** every decision moved to compile time is a branch, a pointer chase, or a virtual call that does not exist at run time.

### 5.1 Deduction, specialisation, variadics

```cpp
template <typename T> struct Traits;                       // primary
template <> struct Traits<int> { /* full specialisation */ };
template <typename T> struct Traits<T*> { /* partial */ };

template <typename... Args>
void log(Args&&... args) { (std::cout << ... << args); }   // fold expression (C++17)

template <typename... Ts> constexpr size_t count = sizeof...(Ts);
```

- Function templates cannot be partially specialised: overload them, or delegate to a class template.
- **CTAD** (C++17): `std::pair p{1, 2.0};` `std::lock_guard lk{m};`
- **Two-phase lookup:** non-dependent names are resolved at definition, dependent names at instantiation. Hence `this->member` or `typename T::type` / `template` keyword in dependent contexts.

### 5.2 SFINAE → concepts

"Substitution Failure Is Not An Error": a failed substitution in the immediate context removes the overload instead of erroring.

```cpp
// Old (C++11/14)
template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
T twice(T x) { return x * 2; }

// C++20 concepts: readable, better errors, participates in overload ordering
template <std::integral T>
T twice(T x) { return x * 2; }

template <typename T>
concept Message = std::is_trivially_copyable_v<T> && requires(const T& m) {
    { m.seq_no() } -> std::convertible_to<uint64_t>;
    { T::msg_type } -> std::convertible_to<char>;
};
```

### 5.3 `constexpr`, `consteval`, `constinit`, `if constexpr`

| Keyword | Meaning |
|---------|---------|
| `constexpr` variable | Must be initialised at compile time, implies `const` |
| `constexpr` function | **May** run at compile time (does when used in a constant expression) |
| `consteval` function (C++20) | **Must** run at compile time (immediate function) |
| `constinit` variable (C++20) | Static storage, initialised at compile time, but **not const**. Kills the static-init-order problem. |
| `if constexpr` (C++17) | Discards the untaken branch at compile time inside templates |

```cpp
constexpr auto make_pow10() {
    std::array<uint64_t, 19> t{};
    uint64_t v = 1;
    for (auto& e : t) { e = v; v *= 10; }
    return t;
}
inline constexpr auto kPow10 = make_pow10();     // lookup table built at compile time

template <typename T>
void encode(const T& v, char* out) {
    if constexpr (std::is_integral_v<T>) write_int(v, out);
    else                                 write_bytes(&v, sizeof v, out);
}
```

### 5.4 CRTP (Curiously Recurring Template Pattern)

Static polymorphism: the base knows the derived type at compile time, so the call is direct and inlinable.

```cpp
template <typename Derived>
struct Strategy {
    void on_tick(const Tick& t) { static_cast<Derived*>(this)->handle(t); }
};
struct MarketMaker : Strategy<MarketMaker> {
    void handle(const Tick& t) { /* inlined into on_tick */ }
};
```

C++23 **deducing this** does the same without the template base:

```cpp
struct Strategy {
    void on_tick(this auto& self, const Tick& t) { self.handle(t); }
};
```

### 5.5 Policy-based design, tag dispatch, type erasure

```cpp
// Policy-based design: behaviour injected as template parameters, zero run-time cost
template <typename LockPolicy, typename AllocPolicy>
class OrderStore : private LockPolicy, private AllocPolicy { /* ... */ };
struct NoLock { void lock() noexcept {} void unlock() noexcept {} };   // single-threaded build
using FastStore = OrderStore<NoLock, PoolAlloc>;
```

- **Tag dispatch:** pick an overload with an empty tag type (`std::random_access_iterator_tag`). Mostly replaced by `if constexpr` and concepts.
- **Type erasure** (`std::function`, `std::any`): hides the concrete type behind a uniform interface. Costs an indirect call and maybe an allocation. Know how to write one (concept/model with a small buffer).
- **Expression templates:** build an expression tree in types so `a + b + c` on vectors compiles to one loop without temporaries (Eigen).

### 5.6 Costs of templates

Code bloat (each instantiation is new code → instruction-cache pressure), compile time, error messages. Mitigate: factor type-independent code into non-template helpers, `extern template` to instantiate once.

---

## 6. Static vs dynamic polymorphism

| Technique | Dispatch | Inlinable | Notes |
|-----------|----------|-----------|-------|
| Virtual function | Run time (vtable) | Only if devirtualised | Open set of types, heap objects, pointer chasing |
| CRTP / templates | Compile time | Yes | Closed at compile time, code bloat |
| `std::variant` + `std::visit` | Run time (jump table / switch) | Per-alternative body yes | Closed set, **values stored inline**, no heap |
| Function pointer | Run time | Rarely | Simple, C-compatible |
| `std::function` | Run time | No | Type-erased, copyable, may heap-allocate if the callable exceeds the small buffer |
| Lambda passed as template param | Compile time | Yes | The zero-cost way to pass a callback |

```cpp
// variant-based message dispatch: no heap, no vtable
using Msg = std::variant<AddOrder, CancelOrder, Trade>;

template <typename... Fs> struct overloaded : Fs... { using Fs::operator()...; };

void handle(const Msg& m, Book& book) {
    std::visit(overloaded{
        [&](const AddOrder& a)    { book.add(a); },
        [&](const CancelOrder& c) { book.cancel(c); },
        [&](const Trade& t)       { book.trade(t); },
    }, m);
}
```

**Helping devirtualisation:** mark classes/methods `final`, use LTO and PGO, keep the concrete type visible.

**Lambdas:** a lambda is an anonymous class with `operator()`. Captures are its data members; its size is the size of its captures. A capture-less lambda converts to a function pointer. `[=]` in a member function captures `this` (pointer), not a copy of the object: lifetime bug source.

**Callbacks on the hot path:** template parameter (`template <typename F> void run(F&& f)`) > non-owning `function_ref` (C++26, or hand-written: `void*` + function pointer) > `std::function`. `std::move_only_function` (C++23) for owning, non-copyable callables.

---

## 7. Memory management and custom allocators

### 7.1 Why `new`/`malloc` are banned on the hot path

- Unbounded time: fast path is ~20-100 ns, slow path takes locks, walks free lists, or calls `mmap`/`brk` (syscall + page faults).
- Fragmentation and poor locality: consecutive allocations may land far apart.
- Contention between threads in the allocator.

**Rule:** allocate everything at startup; the hot path only reuses. Things that allocate secretly: `std::string` beyond SSO, `std::vector` growth, `std::function` with big captures, `std::map`/`unordered_map` insert (a node per element), `std::shared_ptr` creation, `std::any`, exceptions, `std::stringstream`, coroutine frames.

### 7.2 Placement new and manual lifetime

```cpp
alignas(Order) std::byte storage[sizeof(Order)];
Order* o = ::new (storage) Order{id, px, qty};   // construct in existing memory
o->~Order();                                     // destroy manually, memory untouched
```

C++20 helpers: `std::construct_at(p, args...)`, `std::destroy_at(p)`.

### 7.3 Arena / bump allocator

Allocation = pointer increment. No per-object free; reset everything at once. Perfect for per-message or per-cycle scratch memory.

```cpp
class Arena {
    std::byte* begin_; std::byte* cur_; std::byte* end_;
public:
    Arena(std::byte* buf, std::size_t n) noexcept : begin_(buf), cur_(buf), end_(buf + n) {}

    void* allocate(std::size_t n, std::size_t align = alignof(std::max_align_t)) noexcept {
        auto p = (reinterpret_cast<std::uintptr_t>(cur_) + align - 1) & ~(align - 1);
        auto* r = reinterpret_cast<std::byte*>(p);
        if (r + n > end_) return nullptr;
        cur_ = r + n;
        return r;
    }
    void reset() noexcept { cur_ = begin_; }
};
```

### 7.4 Fixed-size object pool (free list)

O(1) allocate and free, no fragmentation, objects stay close together. The standard structure for orders in an order book.

```cpp
template <typename T, std::size_t N>
class ObjectPool {
    union Slot {
        Slot* next;
        alignas(T) unsigned char storage[sizeof(T)];
    };
    std::unique_ptr<Slot[]> slots_{new Slot[N]};
    Slot* free_ = nullptr;
public:
    ObjectPool() {
        for (std::size_t i = N; i-- > 0;) { slots_[i].next = free_; free_ = &slots_[i]; }
    }
    template <typename... A>
    T* create(A&&... a) {
        if (!free_) return nullptr;                 // pool exhausted: size it for the worst day
        Slot* s = free_;
        free_ = s->next;
        return ::new (static_cast<void*>(s->storage)) T(std::forward<A>(a)...);
    }
    void destroy(T* p) noexcept {
        p->~T();
        auto* s = reinterpret_cast<Slot*>(p);
        s->next = free_;
        free_ = s;
    }
};
```

LIFO free list = the most recently freed slot (still hot in cache) is reused first.

### 7.5 `std::pmr` (C++17)

Polymorphic allocators: containers take a `memory_resource*` at run time.

```cpp
std::array<std::byte, 64 * 1024> buf;
std::pmr::monotonic_buffer_resource arena{buf.data(), buf.size(), std::pmr::null_memory_resource()};
std::pmr::vector<Order> orders{&arena};      // no heap; throws bad_alloc if the buffer runs out
```

- `monotonic_buffer_resource` = arena. `unsynchronized_pool_resource` = size-class pools, single-threaded. `synchronized_pool_resource` = thread-safe version.
- Cost: one virtual call per allocation (usually negligible next to malloc).

### 7.6 Virtual memory, pages, TLB

- Memory is mapped in **pages** (4 KB default). First touch of a page = **page fault** (kernel maps and zeroes it). `malloc` of a big block returns instantly; the cost arrives later, on first write, in your hot path.
- **Pre-fault:** touch every page at startup, or `mmap(... MAP_POPULATE)`.
- **`mlockall(MCL_CURRENT | MCL_FUTURE)`:** pin pages in RAM, no swapping.
- **TLB** caches virtual→physical translations. Small pages → many TLB entries → TLB misses (page-table walk, tens to hundreds of cycles). **Huge pages** (2 MB / 1 GB) via `hugetlbfs` or `MAP_HUGETLB` cut TLB misses massively. Transparent Huge Pages (THP) can cause latency spikes from background compaction: often disabled or set to `madvise`, with explicit huge pages used instead.
- **NUMA:** on multi-socket machines memory belongs to a node. Accessing remote-node memory is slower. Linux uses **first-touch** policy: the thread that first writes a page decides its node. So pin the thread first, then allocate and touch. Keep NIC, thread and memory on the same node.

### 7.7 General-purpose allocators

glibc `ptmalloc` (per-thread arenas, tcache), **jemalloc**, **tcmalloc**, **mimalloc** (thread caches + size classes, better multi-thread behaviour). Fine for the cold path; the hot path still uses pools/arenas.

---

## 8. CPU architecture and cache

### 8.1 Cache hierarchy

- L1d/L1i (~32-48 KB, per core), L2 (~1-2 MB, per core), L3 (tens of MB, shared). Unit of transfer = **cache line = 64 bytes** on x86 (128 on Apple M-series).
- **Spatial locality:** touching one byte brings in its 64-byte line. **Temporal locality:** recently used data is still cached.
- Hardware **prefetchers** detect sequential and fixed-stride access. Arrays are fast because of this; linked lists and trees defeat it (**pointer chasing**: each node is a potential miss and the next address is unknown until the current load finishes).

### 8.2 Data-oriented design

```cpp
// AoS: scanning prices drags qty, ids, flags through the cache
struct Order { uint64_t id; int64_t px; uint32_t qty; uint8_t side; /* ... */ };
std::vector<Order> orders;

// SoA: a price scan touches only prices, 8 per cache line, and vectorises
struct Orders {
    std::vector<uint64_t> id;
    std::vector<int64_t>  px;
    std::vector<uint32_t> qty;
    std::vector<uint8_t>  side;
};
```

- **Hot/cold splitting:** keep fields used on the hot path together in the first cache line; move rarely used fields (strings, stats, debug info) to a separate struct reached by pointer/index.
- Use **indices (32-bit) instead of pointers (64-bit)** where possible: half the size, relocatable, shared-memory friendly.
- Prefer flat arrays, sorted vectors, open-addressing hash tables.

### 8.3 False sharing

Two threads write different variables that sit on the same cache line. The line bounces between cores (MESI invalidation); each write costs ~100+ cycles instead of ~1.

```cpp
struct Counters {
    alignas(64) std::atomic<uint64_t> produced;   // each on its own line
    alignas(64) std::atomic<uint64_t> consumed;
};
// Portable constant (C++17, <new>): std::hardware_destructive_interference_size
```

Many codebases pad to 128 bytes because the adjacent-line prefetcher on Intel can couple neighbouring lines.

**True sharing** = threads really write the same variable. Fix by redesign (per-thread data, single writer).

### 8.4 Branch prediction and branchless code

The CPU guesses branch outcomes and speculatively executes. A wrong guess flushes the pipeline (~15-20 cycles). Predictable branches are nearly free; **data-dependent random branches** are the problem.

```cpp
// Branchy: mispredicts ~50% on random data
if (a < b) m = a; else m = b;
// Branchless: compiler emits cmov
m = (a < b) ? a : b;
// Arithmetic form
sum += (x >= threshold) * x;
// Table lookup instead of switch
static constexpr int8_t kSign[2] = {+1, -1};
pos += kSign[side] * qty;
```

- Branchless is not always faster: `cmov` creates a data dependency; a well-predicted branch beats it. Measure.
- Keep error handling out of line (`[[unlikely]]`, `[[gnu::cold]]`, `noinline`) so the hot path is straight-line code.
- Sorted data makes branches predictable (the famous "why is processing a sorted array faster").

### 8.5 Pipeline facts

- **Out-of-order, superscalar:** several independent instructions run per cycle. Long **dependency chains** (each op needs the previous result) limit this; independent accumulators in a loop help.
- **Division is slow.** Division by a compile-time constant becomes multiply+shift. Use power-of-two sizes so `%` becomes `&`.
- **SIMD** (SSE/AVX2/AVX-512): process 4-16+ values per instruction. Get it through auto-vectorisation (check the assembly), intrinsics (`_mm256_*`), or `std::experimental::simd`. Heavy AVX-512 can lower CPU frequency on older Intel chips: measure the whole system.
- **Hyper-threading:** two logical cores share one physical core's execution units and L1/L2. Trading boxes usually disable it or leave the sibling idle.
- **Instruction cache / iTLB:** hot code should be small and contiguous. PGO and cold-attributes do this.
- **Cache warming:** a path that runs rarely (sending an order) is cold when it matters. Keep it warm by running it continuously with dummy data, stopping just before the real send.

---

## 9. Concurrency and the memory model

### 9.1 Basics you must state precisely

- **Data race:** two threads access the same memory location, at least one writes, with no synchronisation → **undefined behaviour**.
- **Race condition:** correctness depends on timing. May exist without any data race.
- `volatile` is **not** for threading. It means "do not optimise away loads/stores" (memory-mapped I/O). It gives no atomicity and no ordering.
- `thread_local`: per-thread storage. Access is cheap in the main executable; through shared libraries it can involve a function call (`__tls_get_addr`).

### 9.2 Mutexes and friends

| Tool | Notes |
|------|-------|
| `std::mutex` | On Linux a futex: uncontended lock/unlock stays in user space (~20 ns). Contended → syscall + sleep → context switch (µs). |
| `std::lock_guard` / `std::scoped_lock` | RAII; `scoped_lock` locks several mutexes without deadlock. |
| `std::unique_lock` | Movable, unlockable; needed for condition variables. |
| `std::shared_mutex` | Reader/writer lock. Heavier than it looks; readers still write the lock's cache line. |
| `std::condition_variable` | Always wait with a predicate (spurious wakeups, lost wakeups). Wake-up latency is µs: not for hot paths. |
| Spinlock | Busy-waits. Good only for very short critical sections with pinned threads and no oversubscription. |

**Deadlock** needs: mutual exclusion, hold-and-wait, no pre-emption, circular wait. Break one (usually: global lock ordering). **Priority inversion:** a low-priority thread holds a lock a high-priority thread needs.

**HFT pattern:** avoid sharing. One pinned thread per job (feed handler, strategy, order gateway), busy-spinning, connected by SPSC lock-free queues. No locks, no sleeping, no condition variables on the hot path.

### 9.3 `std::atomic`

- Operations: `load`, `store`, `exchange`, `compare_exchange_weak/strong`, `fetch_add/sub/and/or/xor`, C++20 `wait/notify`.
- `std::atomic<T>` works for any trivially copyable `T`; it is lock-free only if it fits the hardware (check `is_always_lock_free`). Larger types use a hidden lock.
- `compare_exchange_weak` may fail spuriously (matters on ARM LL/SC): use it in loops. `compare_exchange_strong` for one-shot attempts. On failure both write the current value into `expected`.

```cpp
std::atomic<uint64_t> max_seen{0};
void update_max(uint64_t v) noexcept {
    uint64_t cur = max_seen.load(std::memory_order_relaxed);
    while (v > cur && !max_seen.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {}
}
```

### 9.4 Memory orderings

| Order | Guarantee | Typical use |
|-------|-----------|-------------|
| `relaxed` | Atomicity only, no ordering with other memory | Counters, statistics, own-thread reads of a variable only this thread writes |
| `release` (store) | Everything written before this store is visible to a thread that does an `acquire` load of the same atomic and sees this value | Publishing data: write payload, then release-store the index/flag |
| `acquire` (load) | Pairs with `release` | Consuming published data |
| `acq_rel` | Both, for read-modify-write | CAS, `exchange` in locks |
| `seq_cst` (default) | Single total order of all seq_cst operations | When you cannot prove a weaker order is right; Dekker-style store-then-load patterns |
| `consume` | Discouraged, treated as `acquire`, deprecated in C++26 | Do not use |

**Happens-before:** a release store *synchronises with* an acquire load that reads its value; everything sequenced before the store happens-before everything after the load.

**Hardware view**

- **x86 = TSO** (strong): the only reordering is store→load (store buffer). Plain `mov` already gives acquire/release semantics. `seq_cst` **store** needs `xchg`/`mfence` (expensive, ~20+ cycles); `seq_cst` load is free.
- **ARM / POWER = weak:** loads and stores reorder freely. Wrong memory orders that "work" on x86 break here. Test with ThreadSanitizer and on ARM.
- Any `lock`-prefixed instruction on x86 (`fetch_add`, CAS, `exchange`) is a full barrier regardless of the order you asked for.

### 9.5 Lock-free vocabulary

| Term | Meaning |
|------|---------|
| Obstruction-free | A thread finishes if it runs alone |
| **Lock-free** | Some thread always makes progress (system-wide progress). Individual threads may starve. |
| **Wait-free** | Every thread finishes in a bounded number of steps. SPSC ring buffer is wait-free. |

- **ABA problem:** thread reads A, is paused; others change A→B→A (e.g. node freed and reallocated at the same address); the CAS succeeds wrongly. Fixes: tagged/versioned pointers (counter in the unused upper bits or a double-width CAS), hazard pointers, epoch-based reclamation, or never freeing nodes (pools with indices + version).
- **Safe memory reclamation:** in a lock-free structure you cannot `delete` a node another thread may still be reading. Options: hazard pointers (C++26 `<hazard_pointer>`), epoch-based reclamation, **RCU** (read-copy-update: readers lock-free, writer copies, swaps a pointer, frees after a grace period).
- Lock-free does not mean fast. It means no thread can block the others. A contended CAS loop still bounces cache lines. The fastest design is **no sharing** (single writer principle).

### 9.6 Threads in practice

- `std::thread` must be joined or detached before destruction (else `terminate`). `std::jthread` (C++20) auto-joins and supports `stop_token`.
- **Affinity:** `pthread_setaffinity_np` pins a thread to a core: no migration, warm caches.
- **Busy-spin vs block:** hot threads spin on their queue (`_mm_pause()` in the loop to be kind to the sibling hyper-thread and avoid memory-order mis-speculation on loop exit). This burns a core by design.
- `std::async`, futures, thread pools, coroutines: know them, they belong to the cold path.

---

## 10. Lock-free structures in code

### 10.1 SPSC ring buffer (the most asked HFT structure)

One producer thread, one consumer thread. Wait-free, no CAS.

```cpp
template <typename T, std::size_t N>              // N must be a power of two
class SpscQueue {
    static_assert((N & (N - 1)) == 0, "N must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>);

    alignas(64) std::atomic<std::size_t> head_{0};   // written by consumer only
    alignas(64) std::atomic<std::size_t> tail_{0};   // written by producer only
    alignas(64) T buf_[N];
public:
    bool push(const T& v) noexcept {                 // producer thread
        const auto t = tail_.load(std::memory_order_relaxed);        // own variable
        if (t - head_.load(std::memory_order_acquire) == N) return false;   // full
        buf_[t & (N - 1)] = v;
        tail_.store(t + 1, std::memory_order_release);               // publish
        return true;
    }
    bool pop(T& out) noexcept {                      // consumer thread
        const auto h = head_.load(std::memory_order_relaxed);        // own variable
        if (h == tail_.load(std::memory_order_acquire)) return false;       // empty
        out = buf_[h & (N - 1)];
        head_.store(h + 1, std::memory_order_release);               // free the slot
        return true;
    }
};
```

**Explain in an interview**

- Why no lock: each index has exactly one writer.
- `relaxed` on your own index (nobody else writes it); `acquire` on the other side's index; `release` when publishing, so the element write is visible before the index.
- Indices grow without wrapping; unsigned subtraction gives the size; `& (N-1)` maps to a slot.
- `alignas(64)` puts head and tail on separate cache lines: no false sharing.
- **Optimisation:** each side keeps a **cached copy** of the other side's index and re-reads the atomic only when the cache says full/empty. This removes most cross-core cache-line traffic.

### 10.2 Spinlock (test-and-test-and-set)

```cpp
inline void cpu_relax() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();          // same as _mm_pause()
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

class Spinlock {
    std::atomic<bool> locked_{false};
public:
    void lock() noexcept {
        for (;;) {
            if (!locked_.exchange(true, std::memory_order_acquire)) return;
            while (locked_.load(std::memory_order_relaxed)) cpu_relax();  // spin on read only
        }
    }
    bool try_lock() noexcept {
        return !locked_.load(std::memory_order_relaxed) &&
               !locked_.exchange(true, std::memory_order_acquire);
    }
    void unlock() noexcept { locked_.store(false, std::memory_order_release); }
};
```

Spinning on a plain load keeps the line in shared state; spinning on `exchange` would make every waiter keep stealing the line in exclusive state.

### 10.3 Seqlock (one writer, many readers, readers never block the writer)

Used to publish the latest value (best bid/offer, a reference price) where readers only want the newest snapshot.

```cpp
template <typename T>                      // T trivially copyable
class SeqLock {
    std::atomic<uint64_t> seq_{0};         // odd = write in progress
    T data_{};
public:
    void store(const T& v) noexcept {      // single writer
        const auto s = seq_.load();
        seq_.store(s + 1);                 // now odd
        data_ = v;
        seq_.store(s + 2);                 // even again
    }
    T load() const noexcept {
        T copy;
        uint64_t s0, s1;
        do {
            s0 = seq_.load();
            copy = data_;                  // may be torn; discarded if seq changed
            s1 = seq_.load();
        } while (s0 != s1 || (s0 & 1));
        return copy;
    }
};
```

**Trap:** reading `data_` while the writer writes it is formally a data race in the C++ standard. Real implementations accept this (or copy through atomics word by word). Say so in an interview. The version above uses the default `seq_cst`; production versions weaken the orders carefully.

### 10.4 Other structures to know by name

- **MPSC queue** (many producers, one consumer): e.g. Vyukov intrusive MPSC; used for logging.
- **MPMC bounded queue:** Vyukov's array queue with a per-slot sequence number.
- **LMAX Disruptor:** ring buffer with sequence counters, pre-allocated entries, batching consumers, single-writer principle.
- **Treiber stack**, **Michael-Scott queue:** the classic CAS-based lock-free stack/queue; both hit ABA and reclamation problems.

---

## 11. STL internals and container choice

| Container | Implementation | Hot-path verdict |
|-----------|----------------|------------------|
| `std::array` | Inline fixed array | Best |
| `std::vector` | 3 pointers, contiguous heap block. Growth factor 2 (libstdc++/libc++), 1.5 (MSVC) | Best if `reserve`d up front. Growth = allocate + move all + invalidate everything |
| `std::deque` | Array of fixed-size blocks | OK; stable references on push at ends, an extra indirection |
| `std::list` / `forward_list` | Node per element | Avoid: allocation per node, pointer chasing. Use an **intrusive list** over pool memory instead |
| `std::map` / `set` | Red-black tree, node per element, O(log n) with a cache miss per level | Avoid on hot path |
| `std::unordered_map` | Separate chaining: bucket array → linked nodes. Node per element; rehash on growth | Avoid on hot path; `reserve` if you must |
| `std::flat_map` (C++23), sorted `vector` | Contiguous sorted keys, binary search | Very good for read-mostly small/medium maps |
| Open-addressing maps (Abseil `flat_hash_map`, Boost `unordered_flat_map`, robin-hood, etc.) | Elements in one flat array, SIMD metadata probing | The hash map to use |
| `std::priority_queue` | Binary heap on a vector | Fine; d-ary heaps are more cache-friendly |
| `std::string` | SSO: short strings inline (15 chars libstdc++/MSVC, 22 libc++), else heap | Avoid creating on hot path; use fixed-size char arrays or integer symbol ids |
| `std::string_view`, `std::span` | Pointer + length, non-owning | Use freely; watch lifetimes |
| `std::bitset`, `std::optional`, `std::variant` | Inline storage, no heap | Good |

**Facts interviewers ask**

- **Iterator invalidation:** `vector` insert/push_back invalidates everything on reallocation, else from the insertion point on; `erase` invalidates from the erased position. `deque` push at ends invalidates iterators but not references. Node containers keep other elements valid. `unordered_map` rehash invalidates iterators, not references/pointers.
- `vector<bool>` is a bit-packed special case: no real references, slow per-element access. Avoid.
- `reserve` changes capacity; `resize` changes size (constructs elements). `shrink_to_fit` is non-binding. `clear` keeps capacity.
- Erase idiom: `v.erase(std::remove_if(...), v.end())` or C++20 `std::erase_if(v, pred)`. Order does not matter? **swap-and-pop**: `v[i] = std::move(v.back()); v.pop_back();` O(1).
- `map::operator[]` inserts a default value if the key is missing. Use `find`, `contains` (C++20), `try_emplace`, `insert_or_assign`.
- Heterogeneous lookup: `std::map<std::string, V, std::less<>>` lets you `find(string_view)` without building a `std::string`.
- `std::sort` = introsort, O(n log n), not stable. `std::stable_sort` may allocate. `std::nth_element` O(n) average. `std::lower_bound` on sorted ranges. Small sorted arrays: linear search often beats binary search (predictable branches, prefetch-friendly).
- Small-buffer containers: `boost::container::small_vector`, `static_vector` (C++26 `std::inplace_vector`): fixed capacity inline, never allocates.
- Hash function quality and load factor decide hash-map speed. Integer keys with a good mixer (e.g. multiply-shift/Fibonacci hashing); power-of-two table sizes need good low bits.

---

## 12. Linux and OS tuning

### 12.1 What the kernel does to you

- **Syscalls:** user→kernel transition, ~50-300 ns plus cache/TLB pollution. Hot path makes **zero syscalls** (no `read`, `write`, `clock_gettime` via real syscall, `malloc` slow path, `futex`).
- **vDSO:** `clock_gettime`/`gettimeofday` run in user space through the vDSO (~20 ns), no kernel entry.
- **Context switch:** the scheduler swaps your thread out: registers saved, caches and TLB go cold, µs to recover.
- **Interrupts:** NIC, timer tick, IPIs steal cycles from whichever core they land on.
- **Page faults:** see 7.6.

### 12.2 Tuning checklist (know what each does)

| Setting | Purpose |
|---------|---------|
| `isolcpus=`, `nohz_full=`, `rcu_nocbs=` (kernel boot params) | Remove cores from the general scheduler, stop the periodic timer tick on them, move RCU callbacks away. The core runs only your thread. |
| `taskset` / `pthread_setaffinity_np` / `sched_setaffinity` | Pin thread to an isolated core |
| IRQ affinity (`/proc/irq/N/smp_affinity`), stop `irqbalance` | Keep interrupts off hot cores |
| `SCHED_FIFO` real-time priority (`sched_setscheduler`, `chrt`) | Thread is not pre-empted by normal tasks |
| `mlockall(MCL_CURRENT \| MCL_FUTURE)` | No swap, no late page faults |
| Huge pages (`hugetlbfs`, `MAP_HUGETLB`), THP off or `madvise` | Fewer TLB misses, no compaction stalls |
| CPU governor `performance`, C-states limited (`intel_idle.max_cstate=0`, `processor.max_cstate=1`, or `idle=poll`) | No frequency ramp-up or wake-from-sleep latency |
| Hyper-threading off (or sibling left idle) | No shared execution resources |
| `numactl --cpunodebind --membind` | Thread, memory and NIC on one NUMA node |
| Turbo boost | Often on for single-thread speed, sometimes off for consistency: measure |
| Swap off, `vm.swappiness=0`, `vm.stat_interval` raised | Fewer background kernel interruptions |

### 12.3 IPC and I/O

- **Shared memory** (`shm_open` + `mmap`) with a lock-free ring buffer is the fastest IPC between processes (no syscalls per message). Needs trivially copyable, pointer-free messages (use offsets/indices).
- Pipes, Unix sockets, TCP loopback: each message costs syscalls and copies.
- **`mmap` files** for persistence/journals: writes are memory stores; the kernel flushes in the background. Beware page faults on first touch and writeback stalls.
- **epoll** (readiness-based) and **io_uring** (completion-based, shared rings, batched syscalls): know the model; ultra-low-latency paths busy-poll with kernel bypass instead.
- **Logging:** hot thread writes a small binary record (timestamp, format id, raw args) into an SPSC queue; a background thread formats and writes. No `printf`, no `iostream`, no formatting on the hot path.

---

## 13. Networking and market connectivity

### 13.1 Protocols

| | TCP | UDP |
|-|-----|-----|
| Delivery | Reliable, ordered byte stream | Unreliable datagrams, message boundaries kept |
| Use in trading | **Order entry** (FIX, OUCH, exchange native binary) | **Market data** via multicast (ITCH-style feeds) |
| Issues | Head-of-line blocking, retransmit delays, Nagle | Loss and reordering handled by the application |

- **Multicast:** exchange publishes to a group address; subscribers join via IGMP. Feeds come as redundant **A/B lines**; the handler takes whichever copy of each sequence number arrives first (**line arbitration**).
- **Gap handling:** every packet carries a sequence number. Gap → request retransmission or recover from a snapshot channel while buffering live data.
- **TCP options:** `TCP_NODELAY` (disable Nagle: send small packets immediately), `TCP_QUICKACK`, socket buffer sizes (`SO_RCVBUF`/`SO_SNDBUF`), `SO_BUSY_POLL`.
- **Non-blocking sockets** + busy polling instead of blocking `recv`.
- **Message formats:** FIX (text tag=value, slow to parse), **SBE** (Simple Binary Encoding: fixed offsets, zero-copy decode), ITCH/OUCH (fixed-length binary). Network byte order is **big-endian**; x86 is little-endian (`ntohl`, `__builtin_bswap64`, `std::byteswap`).

### 13.2 Kernel bypass

The kernel network path (interrupt → softirq → protocol stack → socket buffer → wakeup → copy to user) costs several µs and jitters. Bypass maps the NIC's queues into user space and polls them.

| Technology | Notes |
|------------|-------|
| Solarflare/AMD **OpenOnload** | `LD_PRELOAD` drop-in: normal BSD socket API, user-space stack |
| **ef_vi** / **TCPDirect** | Solarflare raw frame / minimal-stack APIs: lowest latency, you handle more yourself |
| **DPDK** | Poll-mode drivers, full user-space packet processing |
| Mellanox/NVIDIA **VMA**, **XDP / AF_XDP** | Other bypass routes |
| **FPGA / SmartNIC** | Parse feed and fire orders in hardware: nanoseconds |

Related terms: zero-copy, RSS (receive-side scaling), interrupt coalescing (turn off for latency), hardware timestamping (`SO_TIMESTAMPING`), **PTP** clock sync, colocation and cross-connects, microwave/millimetre-wave links between exchanges.

### 13.3 Fast parsing habits

- Decode in place from the receive buffer: no copies, no allocation.
- Fixed-offset binary fields → `memcpy` + byte swap.
- Dispatch on message type with a `switch` (jump table) or function-pointer table.
- Write your own integer ↔ ASCII conversion for FIX (no `atoi`/`sprintf`/`stringstream`); `std::from_chars`/`to_chars` (C++17) are the fast, locale-free standard option.

---

## 14. Measurement, benchmarking and profiling

**Rule: never optimise without measuring, and never trust a benchmark you have not tried to break.**

### 14.1 Clocks

| Clock | Cost | Notes |
|-------|------|-------|
| `rdtsc` / `rdtscp` | ~7-25 cycles | CPU timestamp counter. Needs **invariant TSC** (constant rate; all modern x86). `rdtscp` waits for prior instructions and returns the core id; `lfence; rdtsc` to serialise. Convert ticks→ns with a calibrated factor. |
| `clock_gettime(CLOCK_MONOTONIC)` / `steady_clock` | ~20 ns (vDSO) | Use for intervals |
| `CLOCK_REALTIME` / `system_clock` | ~20 ns | Wall time; can jump (NTP/PTP). For timestamps sent to the exchange/logs. |
| NIC hardware timestamps | - | The truth for wire-to-wire latency |

```cpp
inline uint64_t rdtsc() noexcept { return __rdtsc(); }          // <x86intrin.h>
inline uint64_t rdtscp() noexcept { unsigned aux; return __rdtscp(&aux); }
```

### 14.2 Benchmarking traps

- **Dead-code elimination:** the compiler deletes work whose result is unused. Use `benchmark::DoNotOptimize(x)` / `ClobberMemory()` (Google Benchmark).
- **Warm vs cold:** microbenchmarks run with hot caches and trained branch predictors; production hot paths often run cold. Benchmark both.
- **Averages hide tails.** Record every sample into a histogram (HdrHistogram) and report p50/p99/p99.9/p99.99/max.
- **Coordinated omission:** if the load generator waits for a slow response before sending the next request, the stall's effect on the queued requests is never recorded. Measure against intended send times.
- Pin the benchmark thread, isolate the core, fix the CPU frequency, run many iterations, compare distributions.
- Measure the full system (tick-to-trade with hardware timestamps), not only functions.

### 14.3 Tools

| Tool | Use |
|------|-----|
| `perf stat` | Counters: cycles, instructions, **IPC**, cache-misses, branch-misses, context-switches, page-faults |
| `perf record` / `perf report` / flame graphs | Where time goes |
| `perf c2c` | Finds false sharing |
| Intel VTune, AMD uProf | Micro-architectural analysis |
| Valgrind `cachegrind` / `callgrind` | Simulated cache and call profile (slow but deterministic) |
| Compiler Explorer | Check generated assembly |
| Google Benchmark, nanobench | Microbenchmarks |
| ASan, UBSan, **TSan**, MSan | Memory errors, UB, data races, uninitialised reads. Run tests under all of them. |
| `strace` / `ltrace` / `bpftrace` | Prove the hot path makes no syscalls |

---

## 15. HFT system design

### 15.1 Typical architecture

```
Exchange ──UDP multicast──► Feed Handler ──► Order Book ──► Strategy ──► Risk Checks ──► Order Gateway ──TCP──► Exchange
              (A/B lines)    (decode, gaps,   (per symbol)   (signal,     (pre-trade      (encode, session,
                              arbitration)                     decision)    limits)         throttle)
                                   │                               │                              │
                                   └──────────── SPSC queues / shared memory ───────────────────┘
                                                      │
                                           async logger, metrics, drop copy (cold path)
```

- **Tick-to-trade:** time from market-data packet in to order packet out.
- Often the whole hot path runs on **one thread** (run-to-completion event loop) to avoid any hand-off; multi-thread designs hand off through SPSC queues.
- **Determinism:** same inputs → same outputs. Enables record-and-replay of market data for back-testing and debugging.
- **Pre-trade risk** (max order size, position limits, price collars, message-rate throttles, kill switch) is mandatory and sits on the hot path: must be branch-light and O(1).

### 15.2 Order book

Requirements: add / cancel / modify / execute in O(1), best bid/ask in O(1), iteration over top levels cache-friendly.

**Price-time priority (FIFO):** best price first; at the same price, earliest order first.

**Common design**

```cpp
using Price = int64_t;      // fixed-point ticks, never double
using Qty   = uint32_t;
using OrderId = uint64_t;

struct Order {              // lives in an ObjectPool, linked intrusively
    OrderId id;
    Price   px;
    Qty     qty;
    uint8_t side;
    Order*  prev;
    Order*  next;           // FIFO queue within the price level
};

struct Level {
    Price  px;
    Qty    total_qty;
    Order* head;
    Order* tail;
};
```

- **Levels:** array indexed by `(price - min_price) / tick` when the price range is bounded (O(1) everything), or a sorted `vector` of levels with the best at the **back** (most activity is near the top of book, so inserts/erases move few elements). `std::map<Price, Level>` is the textbook answer and the slow one.
- **Order lookup:** `OrderId → Order*` through an open-addressing hash map, or a direct array when ids are dense.
- **Orders at a level:** intrusive doubly linked list (O(1) cancel in the middle), nodes from a pool.
- Track best bid/ask explicitly; update on add/remove.
- L1 = top of book, L2 = aggregated by price level (market-by-price), L3 = every order (market-by-order).

### 15.3 Prices and numbers

- **Never use floating point for prices or money.** Use integer ticks or fixed-point (`price * 10^k` in `int64_t`). Doubles have representation error (0.1 + 0.2 ≠ 0.3), non-associative arithmetic, and equality problems.
- Floats are fine for model signals/fair values; convert to ticks at the boundary with explicit rounding.
- Watch for denormals (very slow arithmetic): set FTZ/DAZ if you do heavy float work.

### 15.4 Matching engine (exchange side, often asked as a design/coding task)

Incoming order → cross against the opposite side while price allows (generate trades, FIFO within level) → rest the remainder in the book (limit) or cancel it (IOC) or reject (FOK if not fully fillable). Know order types: market, limit, IOC, FOK, post-only, stop, iceberg; and events: ack, fill, partial fill, cancel, replace, reject.

### 15.5 Hot path design rules in one place

Pre-allocate everything · no syscalls · no locks · no exceptions · no virtual calls where avoidable · no allocations · no string formatting · integer prices · contiguous data · threads pinned and spinning · caches kept warm · measure everything with hardware timestamps.

---

## 16. Undefined behaviour and pitfalls

The compiler assumes UB never happens and optimises on that assumption. UB can therefore delete your checks or "time travel".

| UB | Note |
|----|------|
| Signed integer overflow | Unsigned wraps (defined). The compiler uses signed-overflow UB to optimise loops. `-fwrapv` defines it. |
| Out-of-bounds access, null/dangling dereference | Including one-past-the-end dereference |
| Use after free / after move of raw resources, double free | ASan finds these |
| Data race | TSan finds these |
| Strict aliasing violation | See 2.5 |
| Reading an uninitialised variable | C++26 makes it "erroneous behaviour" |
| Shift by ≥ width or negative | |
| Misaligned access through a typed pointer | Works on x86, still UB |
| Modifying a `const` object via `const_cast` | |
| Returning reference/pointer/`string_view`/`span` to a local | Dangling |
| Missing `return` in a non-void function | |
| ODR violation | Silent |
| Calling a virtual function from ctor/dtor | Not UB but calls the base version (pure virtual call = UB) |
| Deleting derived through base pointer without virtual destructor | |

**Other pitfalls**

- **Static initialisation order fiasco:** order of dynamic initialisation of globals across TUs is unspecified. Fix: `constinit`/`constexpr`, or function-local statics (thread-safe init since C++11, with a guard check on every call: not free on a hot path).
- **Integer promotion / mixed signedness:** `-1 < 1u` is false. `uint8_t + uint8_t` is `int`. `size_t i = n - 1` with `n == 0` wraps.
- **Lifetime extension** only applies to a temporary bound directly to a `const&`/`&&` local; not through function returns or member access chains. Range-for over a temporary's member was a classic bug (fixed in C++23).
- **Dangling views:** `std::string_view sv = std::string("tmp");` dangles immediately.
- **Lambda captures by reference** that outlive the scope (callbacks, threads).
- **Floating-point comparison** with `==`; NaN compares false with everything, including itself.
- **Implicit conversions / narrowing:** use brace init, `explicit` constructors, `-Wconversion -Wall -Wextra -Werror`.
- **Object slicing** when passing derived by value as base.
- `std::endl` flushes every time. Use `'\n'`.

---

## 17. Modern C++ feature map

Only the features that matter for this kind of work.

| Standard | Features to know |
|----------|------------------|
| **C++11** | Move semantics, rvalue refs, `auto`, lambdas, `constexpr`, `nullptr`, `noexcept`, variadic templates, `unique_ptr`/`shared_ptr`, `std::atomic`, `std::thread`, memory model, `alignas`/`alignof`, `static_assert`, `enum class`, `override`/`final`, `std::array`, `std::chrono`, uniform init |
| **C++14** | Generic lambdas, init-captures (`[p = std::move(p)]`), relaxed `constexpr`, `make_unique`, variable templates, return type deduction |
| **C++17** | Guaranteed copy elision, `if constexpr`, structured bindings, fold expressions, CTAD, `inline` variables, `string_view`, `optional`, `variant`, `any`, `std::pmr`, `from_chars`/`to_chars`, `[[nodiscard]]`/`[[maybe_unused]]`, `std::launder`, `hardware_destructive_interference_size`, `if (init; cond)`, parallel algorithms, `std::byte` |
| **C++20** | Concepts, ranges, coroutines, modules, `consteval`/`constinit`, `std::span`, `<bit>` (`bit_cast`, `popcount`, `countl_zero`), `[[likely]]`/`[[unlikely]]`, `[[no_unique_address]]`, three-way comparison `<=>`, designated initialisers, `jthread`/`stop_token`, `atomic::wait/notify`, `atomic<shared_ptr>`, `std::format`, `constexpr` vector/string, `source_location`, `erase_if`, `contains` |
| **C++23** | `std::expected`, deducing `this`, `flat_map`/`flat_set`, `std::unreachable`, `[[assume]]`, `byteswap`, `move_only_function`, `std::print`, `mdspan`, `start_lifetime_as`, `if consteval`, `std::to_underlying`, `stacktrace` |
| **C++26** (arriving) | `inplace_vector`, `function_ref`, hazard pointers and RCU, static reflection, contracts, `std::execution` (senders/receivers), SIMD library, erroneous behaviour for uninitialised reads |

**Coroutines (C++20) in one paragraph:** functions that can suspend (`co_await`, `co_yield`, `co_return`). Stackless: state lives in a coroutine frame, **heap-allocated unless the compiler elides it**. Good for async I/O code on the cold path; used carefully on hot paths only with custom frame allocators.

---

## 18. Hot path rules checklist

**Memory**
- [ ] Zero heap allocation after startup (verified by overriding `operator new` or with a malloc hook in tests)
- [ ] All pages pre-faulted, `mlockall`, huge pages
- [ ] Pools/arenas sized for the worst day, exhaustion handled explicitly
- [ ] Hot data contiguous and packed in few cache lines; hot/cold split
- [ ] No false sharing (`alignas(64)` on cross-thread variables, verified with `perf c2c`)

**CPU**
- [ ] No unpredictable branches; error paths cold and out of line
- [ ] No division/modulo by non-constants; power-of-two sizes
- [ ] No virtual calls / `std::function` in the inner loop
- [ ] Hot functions inlined (checked in assembly), built with `-O3 -march=<target> -flto` + PGO
- [ ] Hot path kept warm

**OS**
- [ ] Zero syscalls (verified with `strace`/`perf trace`)
- [ ] Threads pinned to isolated cores, busy-spinning, real-time priority
- [ ] IRQs steered away, C-states off, governor `performance`, NUMA-local
- [ ] No locks, no condition variables, no sleeping

**Code**
- [ ] No exceptions thrown, no RTTI
- [ ] No string building/formatting; logging is binary + async
- [ ] Integer/fixed-point prices
- [ ] Trivially copyable messages; decode in place
- [ ] Latency recorded as a histogram on every run; regression tests on p99.9

---

## 19. Interview question bank

Cover the answer, say it aloud, then check.

### C++ language

1. **What does `std::move` do?** Nothing at run time; casts to an rvalue reference so overload resolution can pick the move constructor/assignment.
2. **Why should move constructors be `noexcept`?** `vector` reallocation copies instead of moves otherwise (`move_if_noexcept`, strong guarantee).
3. **`return std::move(x);` good or bad?** Bad: blocks NRVO; locals are already treated as rvalues on return.
4. **Forwarding reference vs rvalue reference?** `T&&` with `T` deduced is a forwarding reference (binds to anything); `Widget&&` or `std::vector<T>&&` is an rvalue reference.
5. **Size of an empty class? As a base?** 1; 0 (EBO).
6. **Cost of a virtual call?** Two loads and an indirect branch; real cost is lost inlining and possible cache/branch miss.
7. **How does `shared_ptr` work and what does a copy cost?** Pointer + control block with atomic strong/weak counts; a copy is an atomic increment.
8. **`make_shared` vs `shared_ptr<T>(new T)`?** One allocation vs two; exception-safe; memory held until weak count reaches zero.
9. **What is SFINAE? What replaced it?** Substitution failure removes an overload; concepts/`requires`.
10. **`constexpr` vs `consteval` vs `constinit`?** May / must run at compile time / static variable initialised at compile time but mutable.
11. **What is CRTP and why use it?** Base templated on derived; static dispatch, inlinable, no vtable.
12. **What is the strict aliasing rule? Legal ways to type-pun?** Section 2.5; `memcpy`, `bit_cast`.
13. **Which operations invalidate `vector` iterators?** Any reallocation; insert/erase from that point on.
14. **`map` vs `unordered_map` vs sorted vector?** Tree O(log n) + misses; chained hash O(1) avg + node alloc + miss; sorted vector O(log n) contiguous, O(n) insert.
15. **What is SSO?** Short strings stored inside the string object, no heap.
16. **Is `i++` on an `int` thread-safe? On `volatile int`?** No and no. Use `std::atomic<int>`.
17. **What happens if a `noexcept` function throws?** `std::terminate`.
18. **Static init order fiasco?** Section 16.
19. **What is `std::launder` for?** Getting a usable pointer to a new object created in storage previously occupied by another.
20. **Difference between `new`, `operator new`, placement new?** Allocate + construct; raw allocation function; construct at a given address.
21. **What is type erasure? How does `std::function` work?** Stores any callable behind a uniform call interface using a small buffer or heap + function pointers/vtable.
22. **Size of a lambda?** Size of its captures (plus padding); 1 if capture-less.

### Concurrency

23. **Data race vs race condition?** Section 9.1.
24. **Explain each memory order and give a use.** Section 9.4.
25. **`compare_exchange_weak` vs `strong`?** Weak may fail spuriously; use in loops.
26. **What is the ABA problem and how do you fix it?** Section 9.5.
27. **Lock-free vs wait-free?** System-wide progress vs per-thread bounded progress.
28. **What is false sharing? How do you detect and fix it?** Section 8.3; `perf c2c`; `alignas(64)`.
29. **Write an SPSC queue and justify every memory order.** Section 10.1.
30. **Mutex vs spinlock: when is each right?** Spinlock only for tiny critical sections with dedicated cores; mutex otherwise.
31. **Why is `seq_cst` store slower on x86?** Needs `xchg`/`mfence` to drain the store buffer; loads and release-stores are plain `mov`.
32. **How does a mutex work on Linux?** Futex: atomic in user space, syscall only when contended.
33. **Why can't you just `delete` a node in a lock-free list?** Another thread may still hold a pointer: needs hazard pointers/epochs/RCU.
34. **What is a seqlock and when do you use it?** Section 10.3.

### Systems and performance

35. **What happens on a cache miss / TLB miss / page fault?** Sections 7.6, 8.1.
36. **Why is iterating a `vector` faster than a `list`?** Contiguity, prefetching, no pointer chasing, no per-node allocation.
37. **AoS vs SoA?** Section 8.2.
38. **Why is a sorted array processed faster by a branchy loop?** Branch prediction.
39. **What does `-O3` do beyond `-O2`? What is LTO? PGO?** Section 1.3.
40. **How do you measure latency correctly?** `rdtsc`/hardware timestamps, histograms, percentiles, coordinated omission.
41. **What is kernel bypass and why is it faster?** Section 13.2.
42. **TCP vs UDP in trading? What is `TCP_NODELAY`?** Section 13.1.
43. **How do you make a thread's latency deterministic on Linux?** Section 12.2.
44. **What are huge pages and why use them?** Fewer TLB misses.
45. **What is NUMA and first-touch?** Section 7.6.
46. **Why avoid floating point for prices?** Section 15.3.
47. **Design a limit order book. Complexity of each operation?** Section 15.2.
48. **How do you log from the hot path?** Binary record to an SPSC queue, format on another thread.
49. **How would you find out why p99.9 latency got worse?** Compare histograms, `perf stat` counters (cache/branch misses, context switches, page faults), check for allocation/syscalls, `perf record` on the tail, check IRQ/CPU isolation.
50. **What allocates memory behind your back in C++?** Section 7.1.

---

## 20. Build these by hand

You only understand them after writing, testing (with TSan/ASan) and benchmarking them.

| # | Project | Skills it proves |
|---|---------|------------------|
| 1 | `unique_ptr`, `shared_ptr` (with control block and `weak_ptr`) | Ownership, move semantics, atomics |
| 2 | `vector` with strong exception guarantee and `emplace_back` | Placement new, move_if_noexcept, allocators |
| 3 | Small-buffer `function` and a `function_ref` | Type erasure |
| 4 | Arena + fixed-size pool allocator, `pmr` resource wrapper | Memory management |
| 5 | SPSC ring buffer (then add index caching), benchmark vs mutex queue | Memory model, false sharing |
| 6 | MPMC bounded queue (Vyukov) | CAS, sequence numbers |
| 7 | Spinlock, seqlock | Atomics |
| 8 | Open-addressing hash map (linear probing / robin hood) | Cache-friendly structures |
| 9 | Limit order book + matching engine, replay a real ITCH file | The core HFT exercise |
| 10 | ITCH or SBE feed parser, zero-copy | Binary protocols, aliasing rules |
| 11 | Async binary logger | Hot/cold separation |
| 12 | UDP multicast receiver + TCP order sender with `epoll`, then busy-poll | Networking |
| 13 | Latency histogram with `rdtsc`, report percentiles | Measurement |
| 14 | Thread pinned to an isolated core: measure jitter before/after tuning | OS tuning |

**Resources**

- Books: *Effective Modern C++* (Meyers) · *C++ Concurrency in Action* (Williams) · *The Art of Writing Efficient Programs* (Pikus) · *C++ High Performance* (Andrist, Sehr) · *Building Low Latency Applications with C++* (Ghosh) · *Computer Systems: A Programmer's Perspective* (Bryant, O'Hallaron) · *Trading and Exchanges* (Harris).
- Papers/articles: *What Every Programmer Should Know About Memory* (Drepper) · Agner Fog's optimisation manuals · Dmitry Vyukov's 1024cores site · Erik Rigtorp's blog (SPSC queue, seqlock, low-latency tuning guide) · LMAX Disruptor paper.
- Talks (CppCon / Meeting C++): Carl Cook *When a Microsecond Is an Eternity* · David Gross *Trading at Light Speed* · Chandler Carruth *Efficiency with Algorithms, Performance with Data Structures* and *There Are No Zero-Cost Abstractions* · Fedor Pikus on atomics and lock-free · Timur Doumler *Want Fast C++? Know Your Hardware* · Mike Acton *Data-Oriented Design and C++* · Herb Sutter *atomic<> Weapons*.

---

## 21. Revision tracker

Tick when you can explain the topic aloud without notes, and again after writing the code.

| Topic | Explained | Coded | Last revised |
|-------|:---------:|:-----:|--------------|
| 1. Compilation, ODR, LTO/PGO, flags | ☐ | ☐ | |
| 2. Layout, alignment, aliasing | ☐ | ☐ | |
| 3. Value categories, move, forwarding, RVO | ☐ | ☐ | |
| 4. RAII, smart pointers, exceptions | ☐ | ☐ | |
| 5. Templates, concepts, constexpr, CRTP | ☐ | ☐ | |
| 6. Polymorphism options and costs | ☐ | ☐ | |
| 7. Allocators, pmr, pages, NUMA | ☐ | ☐ | |
| 8. Cache, false sharing, branches, SIMD | ☐ | ☐ | |
| 9. Memory model, atomics, orderings | ☐ | ☐ | |
| 10. SPSC, spinlock, seqlock | ☐ | ☐ | |
| 11. STL internals | ☐ | ☐ | |
| 12. Linux tuning | ☐ | ☐ | |
| 13. Networking, kernel bypass, protocols | ☐ | ☐ | |
| 14. Benchmarking and profiling | ☐ | ☐ | |
| 15. Order book, matching engine, system design | ☐ | ☐ | |
| 16. UB and pitfalls | ☐ | ☐ | |
| 17. C++11 → C++26 feature map | ☐ | ☐ | |
| 19. Question bank (all 50) | ☐ | ☐ | |
