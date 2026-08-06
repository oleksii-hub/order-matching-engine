#ifndef OME_TESTS_SUPPORT_ENGINE_FIXTURE_HPP
#define OME_TESTS_SUPPORT_ENGINE_FIXTURE_HPP

#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <book/order_book.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <vector>

namespace ome::test_support {

inline const char* name_of(OrderError error) {
    switch (error) {
        case OrderError::InvalidQuantity: return "InvalidQuantity";
        case OrderError::InvalidPrice:    return "InvalidPrice";
        case OrderError::DuplicateId:     return "DuplicateId";
        case OrderError::UnknownOrder:    return "UnknownOrder";
    }
    return "?";
}

// Checks the reason without dereferencing an accepted result: calling .error()
// on a value-holding expected is undefined, so a regression here has to fail
// the test rather than crash it.
template <typename T>
::testing::AssertionResult rejected_with(const std::expected<T, OrderError>& result,
                                         OrderError expected) {
    if (result.has_value()) {
        return ::testing::AssertionFailure()
               << "expected rejection " << name_of(expected) << ", but it was accepted";
    }
    if (result.error() != expected) {
        return ::testing::AssertionFailure()
               << "rejected with " << name_of(result.error()) << ", expected "
               << name_of(expected);
    }
    return ::testing::AssertionSuccess();
}

// Shared setup for the matching scenarios: an engine, its book, and the two
// submissions every scenario starts from.
class EngineTest : public ::testing::Test {
protected:
    // An order expected to rest untouched.
    void rest(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
        const auto trades = engine.submit(OrderRequest{id, side, price, quantity});
        ASSERT_TRUE(trades.has_value()) << "order " << id << " was rejected";
        ASSERT_TRUE(trades->empty()) << "order " << id << " traded, expected it to rest";
    }

    // An order expected to be accepted; returns whatever it traded.
    std::vector<Trade> submit(std::uint64_t id, Side side, std::int64_t price,
                              std::int64_t quantity) {
        auto trades = engine.submit(OrderRequest{id, side, price, quantity});
        EXPECT_TRUE(trades.has_value()) << "order " << id << " was rejected";
        return trades.value_or(std::vector<Trade>{});
    }

    [[nodiscard]] const OrderBook& book() const noexcept {
        return engine.book();
    }

    MatchingEngine engine;
};

} // namespace ome::test_support

#endif // OME_TESTS_SUPPORT_ENGINE_FIXTURE_HPP
