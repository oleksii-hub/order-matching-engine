#pragma once

#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <api/submit_result.hpp>
#include <book/order_book.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <utility>

namespace ome::test_support {

inline const char* name_of(OrderError error) {
    switch (error) {
        case OrderError::InvalidQuantity: return "InvalidQuantity";
        case OrderError::QuantityOutOfRange: return "QuantityOutOfRange";
        case OrderError::InvalidPrice: return "InvalidPrice";
        case OrderError::PriceOutOfRange: return "PriceOutOfRange";
        case OrderError::DuplicateId: return "DuplicateId";
        case OrderError::UnknownOrder: return "UnknownOrder";
    }
    return "?";
}

inline const char* name_of(SubmitOutcome outcome) {
    switch (outcome) {
        case SubmitOutcome::Rested: return "Rested";
        case SubmitOutcome::PartiallyFilled: return "PartiallyFilled";
        case SubmitOutcome::FullyFilled: return "FullyFilled";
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
               << "rejected with " << name_of(result.error()) << ", expected " << name_of(expected);
    }
    return ::testing::AssertionSuccess();
}

// Shared setup for the matching scenarios: an engine and its book.
class EngineTest : public ::testing::Test {
protected:
    // Setup for an order that must rest untouched, checked on all three result
    // fields.
    //
    // Returns an AssertionResult rather than asserting internally, and is
    // [[nodiscard]] so the compiler insists the caller act on it: an ASSERT_*
    // inside a helper returns from the *helper*, leaving the test to run on a
    // precondition that was never established.
    [[nodiscard]] ::testing::AssertionResult rest(std::uint64_t id, Side side, std::int64_t price,
                                                  std::int64_t quantity) {
        const auto result = engine.submit(OrderRequest{id, side, price, quantity});

        if (!result) {
            return ::testing::AssertionFailure()
                   << "order " << id << " was rejected: " << name_of(result.error());
        }
        if (result->outcome() != SubmitOutcome::Rested) {
            return ::testing::AssertionFailure()
                   << "order " << id << " came back " << name_of(result->outcome())
                   << ", expected it to rest untouched";
        }
        if (result->resting_quantity.value() != quantity) {
            return ::testing::AssertionFailure()
                   << "order " << id << " rests " << result->resting_quantity.value()
                   << ", expected the whole " << quantity;
        }
        return ::testing::AssertionSuccess();
    }

    // An order expected to be accepted; hands back the whole result so a caller
    // can look at the trades, the outcome, or the remainder.
    SubmitResult submit(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
        auto result = engine.submit(OrderRequest{id, side, price, quantity});
        if (!result) {
            ADD_FAILURE() << "order " << id << " was rejected: " << name_of(result.error());
            return SubmitResult{};
        }
        return std::move(*result);
    }

    [[nodiscard]] const OrderBook& book() const noexcept {
        return engine.book();
    }

    MatchingEngine engine;
};

} // namespace ome::test_support
