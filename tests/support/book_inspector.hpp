#ifndef OME_TESTS_SUPPORT_BOOK_INSPECTOR_HPP
#define OME_TESTS_SUPPORT_BOOK_INSPECTOR_HPP

#include <book/order_book.hpp>
#include <core/order.hpp>
#include <core/price.hpp>
#include <core/quantity.hpp>
#include <core/side.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

// Test-only inspection built on the engine's own read-only surface: best bid
// price, best ask price, and the FIFO contents of a given price level. Nothing
// here reaches inside the book -- if these three accessors can express every
// invariant the suite needs, the diagnostic surface is sufficient, which is
// itself part of what the suite is checking.
//
// Whole-book views are built by sweeping a bounded price range, so every test
// using them must keep its prices inside [min_price, max_price].
namespace ome::test_support {

struct PriceScan {
    std::int64_t min_price = 1;
    std::int64_t max_price = 200;
};

// Resting orders on one side, best price first, arrival order within a price.
inline std::vector<Order> resting_orders(const OrderBook& book, Side side, PriceScan scan = {}) {
    std::vector<Order> orders;

    if (side == Side::Buy) {
        for (std::int64_t price = scan.max_price; price >= scan.min_price; --price) {
            for (const auto& order : book.orders_at(side, Price{price})) {
                orders.push_back(order);
            }
        }
    } else {
        for (std::int64_t price = scan.min_price; price <= scan.max_price; ++price) {
            for (const auto& order : book.orders_at(side, Price{price})) {
                orders.push_back(order);
            }
        }
    }

    return orders;
}

inline std::vector<OrderId> resting_ids(const OrderBook& book, Side side, PriceScan scan = {}) {
    std::vector<OrderId> ids;
    for (const auto& order : resting_orders(book, side, scan)) {
        ids.push_back(order.order_id());
    }
    return ids;
}

inline std::int64_t resting_quantity(const OrderBook& book, Side side, PriceScan scan = {}) {
    std::int64_t total = 0;
    for (const auto& order : resting_orders(book, side, scan)) {
        total += order.remaining_quantity().value();
    }
    return total;
}

inline std::int64_t resting_quantity(const OrderBook& book, PriceScan scan = {}) {
    return resting_quantity(book, Side::Buy, scan) + resting_quantity(book, Side::Sell, scan);
}

// Best bid < best ask whenever both sides are non-empty. A cross cannot
// persist: it would have matched.
inline ::testing::AssertionResult book_is_not_crossed(const OrderBook& book) {
    const auto best_bid = book.best_bid_price();
    const auto best_ask = book.best_ask_price();

    if (!best_bid || !best_ask) {
        return ::testing::AssertionSuccess();
    }
    if (*best_bid < *best_ask) {
        return ::testing::AssertionSuccess();
    }

    return ::testing::AssertionFailure()
           << "book is crossed: best bid " << best_bid->ticks() << " >= best ask "
           << best_ask->ticks();
}

// Every resting order holds at least one unit.
inline ::testing::AssertionResult resting_quantities_are_positive(const OrderBook& book,
                                                                 PriceScan scan = {}) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side, scan)) {
            if (!order.remaining_quantity().is_positive()) {
                return ::testing::AssertionFailure()
                       << "resting order " << order.order_id().value() << " has quantity "
                       << order.remaining_quantity().value() << ", expected >= 1";
            }
        }
    }

    return ::testing::AssertionSuccess();
}

// No empty price level is retained, so the reported best price always names
// real liquidity and no better-priced level holds orders.
inline ::testing::AssertionResult best_prices_name_real_liquidity(const OrderBook& book,
                                                                 PriceScan scan = {}) {
    const auto best_bid = book.best_bid_price();
    const auto best_ask = book.best_ask_price();

    if (best_bid.has_value() != !book.is_empty(Side::Buy)) {
        return ::testing::AssertionFailure() << "best bid disagrees with is_empty(Buy)";
    }
    if (best_ask.has_value() != !book.is_empty(Side::Sell)) {
        return ::testing::AssertionFailure() << "best ask disagrees with is_empty(Sell)";
    }

    if (best_bid && book.orders_at(Side::Buy, *best_bid).empty()) {
        return ::testing::AssertionFailure()
               << "best bid " << best_bid->ticks() << " names an empty level";
    }
    if (best_ask && book.orders_at(Side::Sell, *best_ask).empty()) {
        return ::testing::AssertionFailure()
               << "best ask " << best_ask->ticks() << " names an empty level";
    }

    for (std::int64_t price = scan.min_price; price <= scan.max_price; ++price) {
        if (!book.orders_at(Side::Buy, Price{price}).empty() && (!best_bid || Price{price} > *best_bid)) {
            return ::testing::AssertionFailure()
                   << "bids rest at " << price << ", better than the reported best bid";
        }
        if (!book.orders_at(Side::Sell, Price{price}).empty() && (!best_ask || Price{price} < *best_ask)) {
            return ::testing::AssertionFailure()
                   << "asks rest at " << price << ", better than the reported best ask";
        }
    }

    return ::testing::AssertionSuccess();
}

// Everything checkable from book state alone, with no knowledge of the
// operation sequence that produced it.
inline ::testing::AssertionResult book_invariants_hold(const OrderBook& book,
                                                       PriceScan scan = {}) {
    if (const auto result = book_is_not_crossed(book); !result) {
        return result;
    }
    if (const auto result = resting_quantities_are_positive(book, scan); !result) {
        return result;
    }
    return best_prices_name_real_liquidity(book, scan);
}

} // namespace ome::test_support

#endif // OME_TESTS_SUPPORT_BOOK_INSPECTOR_HPP
