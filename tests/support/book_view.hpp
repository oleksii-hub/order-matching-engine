#pragma once

#include <support/describe.hpp>

#include <book/order_book.hpp>
#include <core/order.hpp>
#include <core/trade.hpp>
#include <inspection/book_inspection.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// Whole-book views, assembled from the book's own read-only surface.
namespace ome::test_support {

// One side, best price first, arrival order within a price.
inline std::vector<Order> resting_orders(const OrderBook& book, Side side) {
    std::vector<Order> orders;
    for (const Price price : level_prices(book, side)) {
        for (const auto& order : orders_at(book, side, price)) {
            orders.push_back(order);
        }
    }
    return orders;
}

inline std::vector<OrderId> resting_ids(const OrderBook& book, Side side) {
    std::vector<OrderId> ids;
    for (const auto& order : resting_orders(book, side)) {
        ids.push_back(order.id());
    }
    return ids;
}

// One level's queue, front first.
inline std::vector<OrderId> queue_at(const OrderBook& book, Side side, std::int64_t price) {
    std::vector<OrderId> ids;
    for (const auto& order : orders_at(book, side, Price{price})) {
        ids.push_back(order.id());
    }
    return ids;
}

inline std::optional<Order> find_resting(const OrderBook& book, OrderId id) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            if (order.id() == id) {
                return order;
            }
        }
    }
    return std::nullopt;
}

inline std::int64_t resting_quantity(const OrderBook& book, Side side) {
    std::int64_t total = 0;
    for (const auto& order : resting_orders(book, side)) {
        total += order.remaining_quantity().value();
    }
    return total;
}

inline std::int64_t resting_quantity(const OrderBook& book) {
    return resting_quantity(book, Side::Buy) + resting_quantity(book, Side::Sell);
}

inline ::testing::AssertionResult orders_match(const std::vector<Order>& actual,
                                               const std::vector<Order>& expected,
                                               const char* what) {
    if (actual.size() != expected.size()) {
        return ::testing::AssertionFailure()
               << what << ": " << actual.size() << " orders, expected " << expected.size();
    }

    for (std::size_t i = 0; i < actual.size(); ++i) {
        const Order& a = actual[i];
        const Order& b = expected[i];
        if (a.id() != b.id() || a.side() != b.side() || a.price() != b.price() ||
            a.remaining_quantity() != b.remaining_quantity() ||
            a.original_quantity() != b.original_quantity()) {
            return ::testing::AssertionFailure()
                   << what << " differ at " << i << ": " << describe(a) << " vs " << describe(b);
        }
    }

    return ::testing::AssertionSuccess();
}

inline ::testing::AssertionResult trades_match(const std::vector<Trade>& actual,
                                               const std::vector<Trade>& expected) {
    if (actual.size() != expected.size()) {
        return ::testing::AssertionFailure()
               << actual.size() << " trades, expected " << expected.size();
    }

    for (std::size_t i = 0; i < actual.size(); ++i) {
        if (actual[i] != expected[i]) {
            return ::testing::AssertionFailure()
                   << "trade " << i << " differs: " << describe(actual[i]) << " vs "
                   << describe(expected[i]);
        }
    }

    return ::testing::AssertionSuccess();
}

// Everything the book exposes: both sides in priority order with every field
// of every order, and the live-order count. Two equal snapshots mean no caller
// could tell the books apart.
struct BookSnapshot {
    std::vector<Order> bids;
    std::vector<Order> asks;
    std::int64_t live_orders = 0;
};

inline BookSnapshot snapshot_of(const OrderBook& book) {
    return BookSnapshot{.bids = resting_orders(book, Side::Buy),
                        .asks = resting_orders(book, Side::Sell),
                        .live_orders = book.live_order_count()};
}

inline ::testing::AssertionResult snapshots_match(const BookSnapshot& actual,
                                                  const BookSnapshot& expected) {
    if (auto bids = orders_match(actual.bids, expected.bids, "bids"); !bids) {
        return bids;
    }
    if (auto asks = orders_match(actual.asks, expected.asks, "asks"); !asks) {
        return asks;
    }
    if (actual.live_orders != expected.live_orders) {
        return ::testing::AssertionFailure() << "live order count " << actual.live_orders
                                             << ", expected " << expected.live_orders;
    }
    return ::testing::AssertionSuccess();
}

[[nodiscard]] inline ::testing::AssertionResult book_unchanged(const OrderBook& book,
                                                               const BookSnapshot& before) {
    if (auto same = snapshots_match(snapshot_of(book), before); !same) {
        return ::testing::AssertionFailure() << "the book changed: " << same.message();
    }
    return ::testing::AssertionSuccess();
}

} // namespace ome::test_support
