/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-01
 */
#include <bit>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

std::uint32_t float_bits_memcpy(float f) noexcept {
    std::uint32_t u;
    std::memcpy(&u, &f, sizeof u);
    return u;
}
constexpr std::uint32_t float_bits_bitcast(float f) noexcept { return std::bit_cast<std::uint32_t>(f); }
static_assert(float_bits_bitcast(1.0f) == 0x3F800000u);

template <typename T>
constexpr T from_big_endian(T v) noexcept {
    return std::endian::native == std::endian::little ? std::byteswap(v) : v;
}
template <typename T>
constexpr T to_big_endian(T v) noexcept { return from_big_endian(v); }

template <typename T>
T read_be(const unsigned char* p) noexcept {
    T v;
    std::memcpy(&v, p, sizeof v);
    return from_big_endian(v);
}

struct AddOrder {
    std::uint64_t order_id;
    std::uint32_t price;
    std::uint32_t qty;
    char side;
};

AddOrder decode_add_order(const unsigned char* buf) noexcept {
    return AddOrder{
        read_be<std::uint64_t>(buf + 1),
        read_be<std::uint32_t>(buf + 9),
        read_be<std::uint32_t>(buf + 13),
        static_cast<char>(buf[17]),
    };
}

constexpr bool is_pow2(std::uint64_t x) noexcept { return x && !(x & (x - 1)); }
constexpr std::uint64_t round_up_pow2(std::uint64_t x) noexcept { return std::bit_ceil(x); }
constexpr int lowest_set_bit(std::uint64_t x) noexcept { return std::countr_zero(x); }
constexpr int highest_set_bit(std::uint64_t x) noexcept { return 63 - std::countl_zero(x); }
constexpr std::uint64_t clear_lowest_bit(std::uint64_t x) noexcept { return x & (x - 1); }

static_assert(is_pow2(1024) && !is_pow2(1000));
static_assert(round_up_pow2(1000) == 1024);
static_assert(lowest_set_bit(0b101000) == 3);
static_assert(highest_set_bit(0b101000) == 5);
static_assert(std::popcount(0b101101u) == 4);

template <typename F>
void for_each_set_bit(std::uint64_t bits, F&& f) {
    while (bits) {
        f(std::countr_zero(bits));
        bits &= bits - 1;
    }
}

int main() {
    assert(float_bits_memcpy(1.0f) == 0x3F800000u);
    std::printf("bits of 1.0f = 0x%08X\n", float_bits_memcpy(1.0f));

    unsigned char packet[18] = {};
    packet[0] = 'A';
    const std::uint64_t id = to_big_endian<std::uint64_t>(123456789012345ull);
    const std::uint32_t px = to_big_endian<std::uint32_t>(1002500u);
    const std::uint32_t qty = to_big_endian<std::uint32_t>(300u);
    std::memcpy(packet + 1, &id, 8);
    std::memcpy(packet + 9, &px, 4);
    std::memcpy(packet + 13, &qty, 4);
    packet[17] = 'B';

    const AddOrder msg = decode_add_order(packet);
    assert(msg.order_id == 123456789012345ull && msg.price == 1002500u && msg.qty == 300u && msg.side == 'B');
    std::printf("decoded: id=%llu price=%u qty=%u side=%c\n",
                static_cast<unsigned long long>(msg.order_id), msg.price, msg.qty, msg.side);

    const std::uint64_t N = 1024;
    assert((5000 & (N - 1)) == 5000 % N);

    std::printf("set bits of 0b10010010:");
    for_each_set_bit(0b10010010, [](int i) { std::printf(" %d", i); });
    std::printf("\n");
    return 0;
}
