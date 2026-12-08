/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-16
 */
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string_view>
#include <type_traits>
#include <utility>

struct AddOrder   { std::uint64_t id; std::uint32_t px, qty; };
struct CancelOrder{ std::uint64_t id; };
struct TradeMsg   { std::uint64_t id; std::uint32_t qty; };

template <typename M> struct MsgTraits;
template <> struct MsgTraits<AddOrder>    { static constexpr char type = 'A'; static constexpr std::string_view name = "AddOrder"; };
template <> struct MsgTraits<CancelOrder> { static constexpr char type = 'X'; static constexpr std::string_view name = "Cancel"; };
template <> struct MsgTraits<TradeMsg>    { static constexpr char type = 'P'; static constexpr std::string_view name = "Trade"; };

template <typename T> struct RemovePtr     { using type = T; };
template <typename T> struct RemovePtr<T*> { using type = T; };
static_assert(std::is_same_v<RemovePtr<int*>::type, int>);

template <typename... Ts>
constexpr std::size_t total_size = (sizeof(Ts) + ... + 0);
static_assert(total_size<std::uint64_t, std::uint32_t, char> == 13);

template <typename... Args>
constexpr auto sum(Args... args) { return (args + ...); }
static_assert(sum(1, 2, 3, 4) == 10);

template <typename T, typename... Ts>
constexpr bool is_one_of = (std::is_same_v<T, Ts> || ...);
static_assert(is_one_of<int, char, int, double>);

template <typename T, typename... Ts>
constexpr std::size_t index_of() {
    std::size_t i = 0;
    (void)((std::is_same_v<T, Ts> ? true : (++i, false)) || ...);
    return i;
}
static_assert(index_of<CancelOrder, AddOrder, CancelOrder, TradeMsg>() == 1);

template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
constexpr T twice_sfinae(T x) { return x * 2; }

template <std::integral T>
constexpr T twice(T x) { return x * 2; }
static_assert(twice(21) == 42 && twice_sfinae(21) == 42);

template <typename M>
concept WireMessage = std::is_trivially_copyable_v<M> && requires {
    { MsgTraits<M>::type } -> std::convertible_to<char>;
    { MsgTraits<M>::name } -> std::convertible_to<std::string_view>;
};
static_assert(WireMessage<AddOrder>);
static_assert(!WireMessage<int>);

template <WireMessage M>
std::size_t encode(const M& msg, unsigned char* out) noexcept {
    out[0] = static_cast<unsigned char>(MsgTraits<M>::type);
    std::memcpy(out + 1, &msg, sizeof(M));
    return 1 + sizeof(M);
}

template <typename T>
void describe(const T& v) {
    if constexpr (std::is_integral_v<T>)
        std::printf("   integer %lld\n", static_cast<long long>(v));
    else if constexpr (std::is_floating_point_v<T>)
        std::printf("   float   %f\n", static_cast<double>(v));
    else if constexpr (WireMessage<T>)
        std::printf("   message %.*s\n", static_cast<int>(MsgTraits<T>::name.size()), MsgTraits<T>::name.data());
    else
        static_assert(false, "unsupported type");
}

struct NoLock {
    void lock() noexcept {}
    void unlock() noexcept {}
};

template <typename LockPolicy = NoLock>
class PositionKeeper {
    [[no_unique_address]] LockPolicy lock_;
    std::int64_t position_ = 0;
public:
    void on_fill(std::int64_t signed_qty) {
        std::lock_guard guard(lock_);
        position_ += signed_qty;
    }
    std::int64_t position() const noexcept { return position_; }
};
static_assert(sizeof(PositionKeeper<NoLock>) == sizeof(std::int64_t));
static_assert(sizeof(PositionKeeper<std::mutex>) > sizeof(std::int64_t));

int main() {
    unsigned char buf[64];
    const std::size_t n = encode(AddOrder{1, 10050, 200}, buf);
    std::printf("1. encoded %.*s: %zu bytes, type byte '%c'\n",
                static_cast<int>(MsgTraits<AddOrder>::name.size()), MsgTraits<AddOrder>::name.data(), n, buf[0]);

    std::printf("4. if constexpr dispatch:\n");
    describe(42);
    describe(3.5);
    describe(CancelOrder{9});

    PositionKeeper<> fast;
    PositionKeeper<std::mutex> safe;
    fast.on_fill(+100); fast.on_fill(-30);
    safe.on_fill(+5);
    std::printf("5. positions: fast=%lld safe=%lld | sizeof fast=%zu safe=%zu\n",
                static_cast<long long>(fast.position()), static_cast<long long>(safe.position()),
                sizeof(fast), sizeof(safe));
    return 0;
}
