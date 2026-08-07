#pragma once

#include <support/book_view.hpp>

#include <book/order_book.hpp>

#include <gtest/gtest.h>

// The post-conditions checkable from book state alone, without knowing the
// operation sequence that produced it.
namespace ome::test_support {

inline ::testing::AssertionResult book_is_not_crossed(const OrderBook& book) {
    const auto bid = book.best_bid_price();
    const auto ask = book.best_ask_price();

    if (!bid || !ask || *bid < *ask) {
        return ::testing::AssertionSuccess();
    }

    return ::testing::AssertionFailure()
           << "crossed: best bid " << bid->ticks() << " >= best ask " << ask->ticks();
}

// Every resting order holds at least one unit. Compared against zero rather
// than asking the type: Quantity carries no sign invariant of its own, so this
// is the one place that states it.
inline ::testing::AssertionResult resting_quantities_are_positive(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            if (order.remaining_quantity() <= Quantity::zero()) {
                return ::testing::AssertionFailure() << "non-positive resting " << describe(order);
            }
        }
    }
    return ::testing::AssertionSuccess();
}

inline ::testing::AssertionResult levels_are_consistent(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        const auto prices = book.level_prices(side);

        if (prices.empty() != book.is_empty(side)) {
            return ::testing::AssertionFailure() << "level_prices disagrees with is_empty";
        }

        for (const Price price : prices) {
            if (book.orders_at(side, price).empty()) {
                return ::testing::AssertionFailure()
                       << "level " << price.ticks() << " is retained but empty";
            }
        }

        const auto best = side == Side::Buy ? book.best_bid_price() : book.best_ask_price();

        if (best.has_value() != !prices.empty()) {
            return ::testing::AssertionFailure() << "best price disagrees with level_prices";
        }

        if (best && *best != prices.front()) {
            return ::testing::AssertionFailure()
                   << "best price " << best->ticks() << " is not the first level "
                   << prices.front().ticks();
        }
    }

    return ::testing::AssertionSuccess();
}

// Every resting order must be reachable through the id index. Only this
// direction is checkable from outside -- the book has no surface that
// enumerates the index. The reverse fault, a stale index entry whose order
// already left a level, is covered indirectly: the differential test compares
// every cancel against the model, and the sanitizers flag a dangling iterator
// the moment one is dereferenced.
inline ::testing::AssertionResult index_matches_levels(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            if (!book.contains(order.order_id())) {
                return ::testing::AssertionFailure()
                       << "resting but not indexed: " << describe(order);
            }
        }
    }
    return ::testing::AssertionSuccess();
}

inline ::testing::AssertionResult book_invariants_hold(const OrderBook& book) {
    if (const auto r = book_is_not_crossed(book); !r) {
        return r;
    }
    if (const auto r = resting_quantities_are_positive(book); !r) {
        return r;
    }
    if (const auto r = levels_are_consistent(book); !r) {
        return r;
    }
    return index_matches_levels(book);
}

} // namespace ome::test_support
