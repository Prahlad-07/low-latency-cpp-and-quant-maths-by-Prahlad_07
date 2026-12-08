/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-08-06
 */
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <random>
#include <vector>

#include "hft/common.hpp"
#include "hft/order_book.hpp"
#include "hft/timing.hpp"

using hft::OrderBook;
using hft::Side;
using hft::Trade;

static std::uint64_t g_allocs = 0;
void* operator new(std::size_t n) {
    ++g_allocs;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

void test_matching() {
    OrderBook book(9'000, 11'000, 1024);
    std::vector<Trade> trades;
    auto on_trade = [&](const Trade& t) { trades.push_back(t); };

    assert(book.add(1, Side::Buy, 9'999, 100, on_trade));
    assert(book.add(2, Side::Buy, 9'998, 50, on_trade));
    assert(book.add(3, Side::Sell, 10'001, 60, on_trade));
    assert(book.add(4, Side::Sell, 10'001, 40, on_trade));
    assert(book.add(5, Side::Sell, 10'002, 70, on_trade));
    assert(trades.empty());
    assert(book.best_bid() == 9'999 && book.best_ask() == 10'001);
    assert(book.qty_at(Side::Sell, 10'001) == 100 && book.open_orders() == 5);

    assert(book.add(6, Side::Buy, 10'002, 130, on_trade));
    assert(trades.size() == 3);
    assert(trades[0].maker == 3 && trades[0].qty == 60 && trades[0].price == 10'001);
    assert(trades[1].maker == 4 && trades[1].qty == 40 && trades[1].price == 10'001);
    assert(trades[2].maker == 5 && trades[2].qty == 30 && trades[2].price == 10'002);
    assert(book.best_ask() == 10'002 && book.qty_at(Side::Sell, 10'002) == 40);
    assert(book.open_orders() == 3);

    trades.clear();
    assert(book.add(7, Side::Sell, 9'999, 150, on_trade));
    assert(trades.size() == 1 && trades[0].maker == 1 && trades[0].qty == 100);
    assert(book.best_bid() == 9'998 && book.best_ask() == 9'999);
    assert(book.qty_at(Side::Sell, 9'999) == 50);

    assert(book.cancel(7));
    assert(book.best_ask() == 10'002);
    assert(!book.cancel(7) && !book.cancel(999));

    assert(!book.add(2, Side::Buy, 9'990, 10, on_trade));
    assert(!book.add(8, Side::Buy, 9'990, 0, on_trade));
    assert(!book.add(8, Side::Buy, 20'000, 10, on_trade));

    assert(book.cancel(2));
    assert(!book.best_bid().has_value());
    std::printf("matching tests passed (price-time priority, partial fills, cancel, rejects)\n");
    (void)on_trade;
}

void benchmark() {
    constexpr std::size_t kMaxOrders = 1 << 16;
    constexpr int kOps = 2'000'000;

    OrderBook book(0, 20'000, kMaxOrders);
    std::vector<hft::OrderId> live;
    live.reserve(kMaxOrders);

    hft::LatencyHistogram add_lat, cancel_lat;
    std::uint64_t traded_qty = 0, trade_count = 0;
    auto on_trade = [&](const Trade& t) { traded_qty += t.qty; ++trade_count; };

    std::mt19937_64 rng(2025);
    hft::Price mid = 10'000;
    hft::OrderId next_id = 1;

    const std::uint64_t allocs_before = g_allocs;
    const std::uint64_t run_start = hft::now_ns();
    for (int i = 0; i < kOps; ++i) {
        const std::uint64_t r = rng();
        if ((r & 0xFF) == 0) mid += (r >> 8) % 3 - 1;
        mid = mid < 200 ? 200 : (mid > 19'800 ? 19'800 : mid);

        const bool do_cancel = live.size() > 20'000 || (!live.empty() && (r >> 16) % 100 < 45);
        if (do_cancel) {
            const std::size_t k = (r >> 24) % live.size();
            const hft::OrderId id = live[k];
            live[k] = live.back();
            live.pop_back();

            const auto t0 = hft::now_ns();
            const bool ok = book.cancel(id);
            const auto t1 = hft::now_ns();
            hft::do_not_optimize(ok);
            cancel_lat.record(t1 - t0);
        } else {
            const Side side = (r >> 32) & 1 ? Side::Buy : Side::Sell;
            const auto offset = static_cast<hft::Price>((r >> 33) % 20);
            const bool aggressive = (r >> 40) % 10 == 0;
            hft::Price px = side == Side::Buy ? mid - 1 - offset : mid + 1 + offset;
            if (aggressive) px = side == Side::Buy ? mid + 3 : mid - 3;
            const auto qty = static_cast<hft::Qty>(1 + (r >> 44) % 100);
            const hft::OrderId id = next_id++;

            const auto t0 = hft::now_ns();
            const bool ok = book.add(id, side, px, qty, on_trade);
            const auto t1 = hft::now_ns();
            add_lat.record(t1 - t0);
            if (ok) live.push_back(id);
        }
    }
    const std::uint64_t run_ns = hft::now_ns() - run_start;
    const std::uint64_t allocs = g_allocs - allocs_before;

    std::printf("\nbenchmark: %d operations, %llu trades, %llu qty traded, %zu orders resting\n", kOps,
                static_cast<unsigned long long>(trade_count), static_cast<unsigned long long>(traded_qty),
                book.open_orders());
    add_lat.print("add (incl. matching)");
    cancel_lat.print("cancel");
    std::printf("heap allocations while trading: %llu\n", static_cast<unsigned long long>(allocs));
    std::printf("whole run: %.1f ns per operation, including the two clock reads around each one\n",
                double(run_ns) / kOps);
    std::printf("(per-sample values are limited by the clock step: ~1 ns on Linux x86, ~42 ns on Apple silicon)\n");
    if (allocs != 0) std::exit(1);
}

int main() {
    test_matching();
    benchmark();
    return 0;
}
