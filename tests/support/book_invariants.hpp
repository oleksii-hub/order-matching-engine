#pragma once

#include <support/book_view.hpp>

#include <api/order_limits.hpp>
#include <book/order_book.hpp>
#include <inspection/book_inspection.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>

// The post-conditions checkable from book state alone, without knowing the
// operation sequence that produced it.
namespace ome::test_support {

inline ::testing::AssertionResult book_is_not_crossed(const OrderBook& book) {
    const auto bid = best_bid_price(book);
    const auto ask = best_ask_price(book);

    if (!bid || !ask || *bid < *ask) {
        return ::testing::AssertionSuccess();
    }

    return ::testing::AssertionFailure()
           << "crossed: best bid " << bid->ticks() << " >= best ask " << ask->ticks();
}

// Every resting order holds at least one unit, and never more than it started
// with. Compared against zero rather than asking the type: Quantity carries no
// sign invariant of its own, so this is the one place that states it.
inline ::testing::AssertionResult resting_quantities_are_positive(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            if (order.remaining_quantity() <= Quantity::zero()) {
                return ::testing::AssertionFailure() << "non-positive resting " << describe(order);
            }
            if (order.remaining_quantity() > order.original_quantity()) {
                return ::testing::AssertionFailure()
                       << "resting more than its original " << describe(order);
            }
        }
    }
    return ::testing::AssertionSuccess();
}

inline ::testing::AssertionResult levels_are_consistent(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        const auto prices = level_prices(book, side);

        if (prices.empty() != is_empty(book, side)) {
            return ::testing::AssertionFailure() << "level_prices disagrees with is_empty";
        }

        for (std::size_t i = 1; i < prices.size(); ++i) {
            const bool worse =
                side == Side::Buy ? prices[i] < prices[i - 1] : prices[i] > prices[i - 1];
            if (!worse) {
                return ::testing::AssertionFailure()
                       << name_of(side) << " level " << prices[i].ticks()
                       << " is not strictly worse than " << prices[i - 1].ticks();
            }
        }

        for (const Price price : prices) {
            const auto orders = orders_at(book, side, price);
            if (orders.empty()) {
                return ::testing::AssertionFailure()
                       << "level " << price.ticks() << " is retained but empty";
            }
            for (const auto& order : orders) {
                if (order.side() != side || order.price() != price) {
                    return ::testing::AssertionFailure() << describe(order) << " is filed at "
                                                         << name_of(side) << " " << price.ticks();
                }
            }
        }

        const auto best = book.best_order(side);

        if (best.has_value() != !prices.empty()) {
            return ::testing::AssertionFailure() << "best order disagrees with level_prices";
        }

        if (best && (best->price != prices.front() ||
                     best->id != orders_at(book, side, prices.front()).front().id())) {
            return ::testing::AssertionFailure()
                   << "best order " << best->id.value() << " at " << best->price.ticks()
                   << " is not the front of the first level " << prices.front().ticks();
        }
    }

    return ::testing::AssertionSuccess();
}

// Every resting order must be reachable through the id index, and the index
// must report exactly what the level holds. The reverse fault, a stale index
// entry whose order already left a level, shows up in the live-order count
// below and in the differential test's cancels and replaces.
inline ::testing::AssertionResult index_matches_levels(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            const auto found = book.find(order.id());
            if (!found) {
                return ::testing::AssertionFailure()
                       << "resting but not indexed: " << describe(order);
            }
            if (found->side != order.side() || found->price != order.price() ||
                found->remaining_quantity != order.remaining_quantity() ||
                found->original_quantity != order.original_quantity()) {
                return ::testing::AssertionFailure()
                       << "index disagrees with the level for " << describe(order);
            }
        }
    }
    return ::testing::AssertionSuccess();
}

inline ::testing::AssertionResult live_order_count_is_exact(const OrderBook& book) {
    const auto resting = static_cast<std::int64_t>(resting_orders(book, Side::Buy).size() +
                                                   resting_orders(book, Side::Sell).size());
    const std::int64_t reported = book.live_order_count();

    if (reported != resting) {
        return ::testing::AssertionFailure()
               << "live_order_count() is " << reported << " but " << resting << " orders rest";
    }
    if (reported > MaxLiveOrders) {
        return ::testing::AssertionFailure()
               << reported << " live orders exceed MaxLiveOrders " << MaxLiveOrders;
    }
    return ::testing::AssertionSuccess();
}

inline ::testing::AssertionResult book_invariants_hold(const OrderBook& book) {
    if (auto r = book_is_not_crossed(book); !r) {
        return r;
    }
    if (auto r = resting_quantities_are_positive(book); !r) {
        return r;
    }
    if (auto r = levels_are_consistent(book); !r) {
        return r;
    }
    if (auto r = index_matches_levels(book); !r) {
        return r;
    }
    return live_order_count_is_exact(book);
}

} // namespace ome::test_support
