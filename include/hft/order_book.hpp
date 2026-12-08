/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-03-23
 */
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "hft/flat_hash_map.hpp"

namespace hft {

using OrderId = std::uint64_t;
using Price = std::int64_t;
using Qty = std::uint32_t;

enum class Side : std::uint8_t { Buy, Sell };

struct Trade {
    OrderId maker;
    OrderId taker;
    Price price;
    Qty qty;
};

class OrderBook {
    static constexpr std::uint32_t kNull = ~0u;

    struct Order {
        OrderId id;
        Qty qty;
        std::uint32_t level;
        std::uint32_t prev;
        std::uint32_t next;
        Side side;
    };

    struct Level {
        std::uint64_t total_qty = 0;
        std::uint32_t head = kNull;
        std::uint32_t tail = kNull;
    };

    Price min_px_;
    std::int64_t n_levels_;
    std::vector<Level> bids_;
    std::vector<Level> asks_;
    std::int64_t best_bid_;
    std::int64_t best_ask_;

    std::vector<Order> pool_;
    std::uint32_t free_head_ = kNull;
    FlatHashMap<OrderId, std::uint32_t> by_id_;

    std::vector<Level>& side_levels(Side s) noexcept { return s == Side::Buy ? bids_ : asks_; }

    void unlink_and_free(std::uint32_t idx) noexcept {
        Order& o = pool_[idx];
        Level& lvl = side_levels(o.side)[o.level];

        if (o.prev != kNull) pool_[o.prev].next = o.next; else lvl.head = o.next;
        if (o.next != kNull) pool_[o.next].prev = o.prev; else lvl.tail = o.prev;

        by_id_.erase(o.id);
        o.next = free_head_;
        free_head_ = idx;
    }

    void fix_best_bid() noexcept {
        while (best_bid_ >= 0 && bids_[static_cast<std::size_t>(best_bid_)].head == kNull) --best_bid_;
    }
    void fix_best_ask() noexcept {
        while (best_ask_ < n_levels_ && asks_[static_cast<std::size_t>(best_ask_)].head == kNull) ++best_ask_;
    }

    template <typename OnTrade>
    void match_level(Level& lvl, Price px, OrderId taker, Qty& remaining, OnTrade& on_trade) {
        while (remaining > 0 && lvl.head != kNull) {
            const std::uint32_t idx = lvl.head;
            Order& maker = pool_[idx];
            const Qty fill = std::min(remaining, maker.qty);

            on_trade(Trade{maker.id, taker, px, fill});

            maker.qty -= fill;
            lvl.total_qty -= fill;
            remaining -= fill;
            if (maker.qty == 0) unlink_and_free(idx);
        }
    }

public:
    OrderBook(Price min_price, Price max_price, std::size_t max_orders)
        : min_px_(min_price),
          n_levels_(max_price - min_price + 1),
          bids_(static_cast<std::size_t>(n_levels_)),
          asks_(static_cast<std::size_t>(n_levels_)),
          best_bid_(-1),
          best_ask_(n_levels_),
          pool_(max_orders),
          by_id_(max_orders) {
        for (std::size_t i = max_orders; i-- > 0;) {
            pool_[i].next = free_head_;
            free_head_ = static_cast<std::uint32_t>(i);
        }
    }

    template <typename OnTrade>
    bool add(OrderId id, Side side, Price price, Qty qty, OnTrade&& on_trade) {
        const std::int64_t lvl_idx = price - min_px_;
        if (qty == 0 || lvl_idx < 0 || lvl_idx >= n_levels_) return false;
        if (free_head_ == kNull || by_id_.contains(id)) return false;

        Qty remaining = qty;

        if (side == Side::Buy) {
            while (remaining > 0 && best_ask_ < n_levels_ && best_ask_ <= lvl_idx) {
                match_level(asks_[static_cast<std::size_t>(best_ask_)], min_px_ + best_ask_, id,
                            remaining, on_trade);
                fix_best_ask();
            }
        } else {
            while (remaining > 0 && best_bid_ >= 0 && best_bid_ >= lvl_idx) {
                match_level(bids_[static_cast<std::size_t>(best_bid_)], min_px_ + best_bid_, id,
                            remaining, on_trade);
                fix_best_bid();
            }
        }

        if (remaining == 0) return true;

        const std::uint32_t idx = free_head_;
        Order& o = pool_[idx];
        free_head_ = o.next;

        Level& lvl = side_levels(side)[static_cast<std::size_t>(lvl_idx)];
        o = Order{id, remaining, static_cast<std::uint32_t>(lvl_idx), lvl.tail, kNull, side};
        if (lvl.tail != kNull) pool_[lvl.tail].next = idx; else lvl.head = idx;
        lvl.tail = idx;
        lvl.total_qty += remaining;
        by_id_.insert(id, idx);

        if (side == Side::Buy) best_bid_ = std::max(best_bid_, lvl_idx);
        else                   best_ask_ = std::min(best_ask_, lvl_idx);
        return true;
    }

    bool cancel(OrderId id) noexcept {
        const std::uint32_t* found = by_id_.find(id);
        if (!found) return false;
        const std::uint32_t idx = *found;
        const Order& o = pool_[idx];
        const Side side = o.side;

        side_levels(side)[o.level].total_qty -= o.qty;
        unlink_and_free(idx);
        if (side == Side::Buy) fix_best_bid(); else fix_best_ask();
        return true;
    }

    std::optional<Price> best_bid() const noexcept {
        return best_bid_ >= 0 ? std::optional<Price>(min_px_ + best_bid_) : std::nullopt;
    }
    std::optional<Price> best_ask() const noexcept {
        return best_ask_ < n_levels_ ? std::optional<Price>(min_px_ + best_ask_) : std::nullopt;
    }

    std::uint64_t qty_at(Side side, Price price) const noexcept {
        const std::int64_t i = price - min_px_;
        if (i < 0 || i >= n_levels_) return 0;
        return (side == Side::Buy ? bids_ : asks_)[static_cast<std::size_t>(i)].total_qty;
    }

    std::size_t open_orders() const noexcept { return by_id_.size(); }
};

}
