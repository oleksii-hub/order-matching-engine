#ifndef OME_TESTS_SUPPORT_BOOK_VIEW_HPP
#define OME_TESTS_SUPPORT_BOOK_VIEW_HPP

#include <book/order_book.hpp>
#include <core/order.hpp>
#include <core/trade.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

// Whole-book views, assembled from the book's own read-only surface.
namespace ome::test_support {

// One side, best price first, arrival order within a price.
inline std::vector<Order> resting_orders(const OrderBook& book, Side side) {
    std::vector<Order> orders;
    for (const Price price : book.level_prices(side)) {
        for (const auto& order : book.orders_at(side, price)) {
            orders.push_back(order);
        }
    }
    return orders;
}

inline std::vector<OrderId> resting_ids(const OrderBook& book, Side side) {
    std::vector<OrderId> ids;
    for (const auto& order : resting_orders(book, side)) {
        ids.push_back(order.order_id());
    }
    return ids;
}

inline std::optional<Order> find_resting(const OrderBook& book, OrderId id) {
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side)) {
            if (order.order_id() == id) {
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

inline std::string describe(const Order& order) {
    std::ostringstream out;
    out << "{id=" << order.order_id().value()
        << " side=" << (order.side() == Side::Buy ? "Buy" : "Sell")
        << " price=" << order.price().ticks()
        << " remaining=" << order.remaining_quantity().value()
        << " original=" << order.original_quantity().value() << "}";
    return out.str();
}

inline std::string describe(const Trade& trade) {
    std::ostringstream out;
    out << "{trade=" << trade.trade_id.value() << " maker=" << trade.maker_order_id.value()
        << " taker=" << trade.taker_order_id.value()
        << " aggressor=" << (trade.aggressor_side == Side::Buy ? "Buy" : "Sell")
        << " price=" << trade.price.ticks() << " qty=" << trade.quantity.value() << "}";
    return out.str();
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
        if (a.order_id() != b.order_id() || a.side() != b.side() || a.price() != b.price() ||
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
        const Trade& a = actual[i];
        const Trade& b = expected[i];
        if (a.trade_id != b.trade_id || a.maker_order_id != b.maker_order_id ||
            a.taker_order_id != b.taker_order_id || a.aggressor_side != b.aggressor_side ||
            a.price != b.price || a.quantity != b.quantity) {
            return ::testing::AssertionFailure()
                   << "trade " << i << " differs: " << describe(a) << " vs " << describe(b);
        }
    }

    return ::testing::AssertionSuccess();
}

} // namespace ome::test_support

#endif // OME_TESTS_SUPPORT_BOOK_VIEW_HPP
