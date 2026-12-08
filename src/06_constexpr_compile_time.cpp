/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-05-19
 */
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string_view>

constexpr auto make_pow10() {
    std::array<std::uint64_t, 20> t{};
    std::uint64_t v = 1;
    for (auto& e : t) { e = v; v *= 10; }
    return t;
}
inline constexpr auto kPow10 = make_pow10();
static_assert(kPow10[6] == 1'000'000);

constexpr auto make_digit_pairs() {
    std::array<char, 200> t{};
    for (int i = 0; i < 100; ++i) {
        t[2 * i] = static_cast<char>('0' + i / 10);
        t[2 * i + 1] = static_cast<char>('0' + i % 10);
    }
    return t;
}
inline constexpr auto kDigitPairs = make_digit_pairs();

constexpr int digit_count(std::uint64_t v) noexcept {
    int n = 1;
    while (n < 20 && v >= kPow10[n]) ++n;
    return n;
}

constexpr int u64_to_chars(std::uint64_t v, char* out) noexcept {
    const int len = digit_count(v);
    int pos = len;
    while (v >= 100) {
        const auto r = static_cast<unsigned>(v % 100);
        v /= 100;
        out[--pos] = kDigitPairs[2 * r + 1];
        out[--pos] = kDigitPairs[2 * r];
    }
    if (v >= 10) {
        out[--pos] = kDigitPairs[2 * v + 1];
        out[--pos] = kDigitPairs[2 * v];
    } else {
        out[--pos] = static_cast<char>('0' + v);
    }
    return len;
}

constexpr std::uint64_t parse_u64(std::string_view s) noexcept {
    std::uint64_t v = 0;
    for (char ch : s) v = v * 10 + static_cast<std::uint64_t>(ch - '0');
    return v;
}
static_assert(parse_u64("1234567") == 1234567);

constexpr std::int64_t parse_price(std::string_view s, int decimals = 4) noexcept {
    std::int64_t whole = 0, frac = 0;
    int frac_digits = 0;
    bool seen_dot = false;
    for (char ch : s) {
        if (ch == '.') { seen_dot = true; continue; }
        if (!seen_dot) whole = whole * 10 + (ch - '0');
        else if (frac_digits < decimals) { frac = frac * 10 + (ch - '0'); ++frac_digits; }
    }
    return whole * static_cast<std::int64_t>(kPow10[decimals]) +
           frac * static_cast<std::int64_t>(kPow10[decimals - frac_digits]);
}
static_assert(parse_price("101.25") == 1'012'500);
static_assert(parse_price("0.0001") == 1);
static_assert(parse_price("42") == 420'000);

constexpr std::uint64_t fnv1a(std::string_view s) noexcept {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (char ch : s) { h ^= static_cast<unsigned char>(ch); h *= 0x100000001b3ull; }
    return h;
}
consteval std::uint64_t operator""_h(const char* s, std::size_t n) { return fnv1a({s, n}); }

enum class Venue { Nasdaq, Nyse, Cme, Unknown };

constexpr Venue venue_from_string(std::string_view s) noexcept {
    switch (fnv1a(s)) {
        case "NASDAQ"_h: return Venue::Nasdaq;
        case "NYSE"_h:   return Venue::Nyse;
        case "CME"_h:    return Venue::Cme;
        default:         return Venue::Unknown;
    }
}
static_assert(venue_from_string("CME") == Venue::Cme);

constinit std::uint64_t g_next_order_id = 1'000'000;

struct Header { std::uint16_t len; std::uint8_t type; std::uint8_t flags; std::uint32_t seq; };
static_assert(sizeof(Header) == 8, "wire header must be exactly 8 bytes");

int main() {
    char buf[24];
    int n = u64_to_chars(9876543210ull, buf);
    std::printf("u64_to_chars  : %.*s (%d chars)\n", n, buf, n);
    assert(std::string_view(buf, static_cast<std::size_t>(n)) == "9876543210");
    n = u64_to_chars(7, buf);
    assert(n == 1 && buf[0] == '7');
    n = u64_to_chars(100, buf);
    assert(std::string_view(buf, static_cast<std::size_t>(n)) == "100");

    std::printf("parse_price   : \"250.5\" -> %lld ticks\n", static_cast<long long>(parse_price("250.5")));
    std::printf("venue         : NYSE -> %d\n", static_cast<int>(venue_from_string("NYSE")));
    std::printf("next order id : %llu\n", static_cast<unsigned long long>(g_next_order_id++));
    return 0;
}
