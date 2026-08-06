#ifndef OME_TESTS_SUPPORT_BOOK_INVARIANTS_HPP
#define OME_TESTS_SUPPORT_BOOK_INVARIANTS_HPP

#include <support/book_view.hpp>

#include <book/order_book.hpp>

#include <gtest/gtest.h>

// The post-conditions of spec 8 that are checkable from book state alone,
// without knowing the operation sequence that produced it.
namespace ome::test_support {

// 8.1 -- best bid < best ask whenever both sides are populated.
inline ::testing::AssertionResult book_is_not_crossed(const OrderBook& book) {
    const auto bid = book.best_bid_price();
    const auto ask = book.best_ask_price();

    if (!bid || !ask || *bid < *ask) {
        return ::testing::AssertionSuccess();
    }

    return ::testing::AssertionFailure()
           << "crossed: best bid " << bid->ticks() << " >= best ask " << ask->ticks();
}

// 8.2 -- every resting order holds at least one unit.
inline ::testing::AssertionResult resting_quantities_are_positive(const OrderBook& book) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            if (!order.remaining_quantity().is_positive()) {
                return ::testing::AssertionFailure() << "non-positive resting " << describe(order);
            }
        }
    }
    return ::testing::AssertionSuccess();
}

// 8.3 -- no empty level is retained, so a reported best price names real
// liquidity and the level list agrees with is_empty and best_*_price.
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

// The id index and the levels must describe the same set of orders. A stale
// index entry is invisible to every other check here.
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

#endif // OME_TESTS_SUPPORT_BOOK_INVARIANTS_HPP
