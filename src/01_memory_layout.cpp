/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-04-28
 */
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "hft/common.hpp"

struct BadOrder {
    char side;
    double price;
    char type;
    int qty;
};

struct GoodOrder {
    double price;
    int qty;
    char side;
    char type;
};

static_assert(sizeof(BadOrder) == 24);
static_assert(sizeof(GoodOrder) == 16);

struct alignas(hft::kCacheLine) PaddedCounter {
    std::uint64_t value;
};
static_assert(alignof(PaddedCounter) == hft::kCacheLine);
static_assert(sizeof(PaddedCounter) == hft::kCacheLine);

#pragma pack(push, 1)
struct WireAddOrder {
    char msg_type;
    std::uint64_t order_id;
    std::uint32_t price;
    std::uint32_t qty;
    char side;
};
#pragma pack(pop)
static_assert(sizeof(WireAddOrder) == 18);
static_assert(offsetof(WireAddOrder, order_id) == 1);

struct Plain {
    std::uint32_t x;
};
struct WithVirtual {
    virtual ~WithVirtual() = default;
    std::uint32_t x;
};
static_assert(sizeof(Plain) == 4);
static_assert(sizeof(WithVirtual) == 16);

struct Empty {};
struct AsMember {
    Empty e;
    int x;
};
struct AsBase : Empty {
    int x;
};
struct NoUnique {
    [[no_unique_address]] Empty e;
    int x;
};

static_assert(sizeof(Empty) == 1);
static_assert(sizeof(AsMember) == 8);
static_assert(sizeof(AsBase) == 4);
static_assert(sizeof(NoUnique) == 4);

static_assert(std::is_trivially_copyable_v<GoodOrder>);
static_assert(std::is_standard_layout_v<GoodOrder>);
static_assert(!std::is_trivially_copyable_v<WithVirtual>);

struct InstrumentCold {
    char description[96];
    char exchange[16];
    std::uint64_t listing_date;
};
struct InstrumentHot {
    std::int64_t best_bid;
    std::int64_t best_ask;
    std::int64_t position;
    std::uint32_t tick_size;
    std::uint32_t cold_index;
};
static_assert(sizeof(InstrumentHot) <= 64);

int main() {
    std::printf("BadOrder   size=%zu align=%zu\n", sizeof(BadOrder), alignof(BadOrder));
    std::printf("GoodOrder  size=%zu align=%zu\n", sizeof(GoodOrder), alignof(GoodOrder));
    std::printf("  offsets bad : side=%zu price=%zu type=%zu qty=%zu\n",
                offsetof(BadOrder, side), offsetof(BadOrder, price),
                offsetof(BadOrder, type), offsetof(BadOrder, qty));
    std::printf("  offsets good: price=%zu qty=%zu side=%zu type=%zu\n",
                offsetof(GoodOrder, price), offsetof(GoodOrder, qty),
                offsetof(GoodOrder, side), offsetof(GoodOrder, type));
    std::printf("PaddedCounter size=%zu (one cache line)\n", sizeof(PaddedCounter));
    std::printf("WireAddOrder  size=%zu (packed)\n", sizeof(WireAddOrder));
    std::printf("Plain=%zu WithVirtual=%zu (vptr)\n", sizeof(Plain), sizeof(WithVirtual));
    std::printf("Empty=%zu AsMember=%zu AsBase=%zu NoUnique=%zu\n",
                sizeof(Empty), sizeof(AsMember), sizeof(AsBase), sizeof(NoUnique));
    std::printf("InstrumentHot=%zu InstrumentCold=%zu\n", sizeof(InstrumentHot), sizeof(InstrumentCold));

    PaddedCounter a, b;
    std::printf("&a %% line = %zu, &b %% line = %zu\n",
                reinterpret_cast<std::uintptr_t>(&a) % hft::kCacheLine,
                reinterpret_cast<std::uintptr_t>(&b) % hft::kCacheLine);
    return 0;
}
