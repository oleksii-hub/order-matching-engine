// ===========================================================================
// OrderRequest is the engine's boundary: everything in it is untrusted input,
// so every field must be able to *hold* a value the caller deserves to be
// rejected for. That is why price and quantity are raw integers here and become
// Price and Quantity only after validation has run.
//
// The alternative -- a strongly typed field whose constructor asserts -- moves
// the check to the wrong side of the boundary. A caller's bad value would then
// abort the process in a debug build and slip through in a release build, where
// a negative quantity does not merely rest: it runs through the matching loop
// and *adds* to the order it "matches" against.
//
//     resting sell 10 + incoming buy of -5  ->  resting sell 15, trade qty -5
//
// These tests exist to keep that door shut in every build configuration.
// ===========================================================================

#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>
#include <validation/order_validator.hpp>

#include <cstdint>
#include <limits>
#include <type_traits>

namespace {

using namespace ome;

constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();

OrderRequest valid_request() {
    return OrderRequest{OrderId{1}, Side::Buy, 100, 10};
}

class BoundaryContractTest : public ::testing::Test {
protected:
    OrderBook order_book;
    MatchingEngine matching_engine{order_book};
};

// --- The DTO's shape --------------------------------------------------------

// Both numeric fields carry untrusted input and must be symmetric: a raw
// integer wide enough to represent every value the validator has to reject.
TEST(OrderRequestShapeTest, PriceAndQuantityAreRawIntegers) {
    static_assert(std::is_same_v<decltype(OrderRequest::price), std::int64_t>);
    static_assert(std::is_same_v<decltype(OrderRequest::quantity), std::int64_t>);
    SUCCEED();
}

TEST(OrderRequestShapeTest, CanRepresentValuesThatMustBeRejected) {
    const OrderRequest request{OrderId::invalid(), Side::Buy, -1, -1};

    EXPECT_EQ(request.price, -1);
    EXPECT_EQ(request.quantity, -1);
}

// --- Validator: quantity ----------------------------------------------------

TEST(BoundaryValidatorTest, NegativeQuantity_IsRejected) {
    OrderRequest request = valid_request();
    request.quantity = -5;

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(BoundaryValidatorTest, ZeroQuantity_IsRejected) {
    OrderRequest request = valid_request();
    request.quantity = 0;

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(BoundaryValidatorTest, MostNegativeQuantity_IsRejected) {
    OrderRequest request = valid_request();
    request.quantity = int64_min;

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(BoundaryValidatorTest, SmallestPositiveQuantity_IsAccepted) {
    OrderRequest request = valid_request();
    request.quantity = 1;

    EXPECT_TRUE(OrderValidator::validate(request).has_value());
}

TEST(BoundaryValidatorTest, LargestQuantity_IsAccepted) {
    OrderRequest request = valid_request();
    request.quantity = int64_max;

    EXPECT_TRUE(OrderValidator::validate(request).has_value());
}

// --- Validator: price -------------------------------------------------------

TEST(BoundaryValidatorTest, MostNegativePrice_IsRejected) {
    OrderRequest request = valid_request();
    request.price = int64_min;

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

// --- Engine: rejection is inspectable, never fatal --------------------------
//
// Invalid boundary input must come back as an error value in *every* build
// configuration. No abort, no undefined behaviour, no silent acceptance.

TEST_F(BoundaryContractTest, NegativeQuantity_IsRejectedAndBookUnchanged) {
    const auto result =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, -5});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
}

// The failure this whole file exists for: a negative quantity that reaches the
// matching loop *adds* to the resting order it "matches" against, creating
// quantity out of nothing.
TEST_F(BoundaryContractTest, NegativeQuantity_CannotCreateLiquidity) {
    ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());

    const auto result = matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, -5});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);

    const Order* maker = order_book.find(OrderId{1});
    ASSERT_NE(maker, nullptr);
    EXPECT_EQ(maker->remaining_quantity(), Quantity{10});
    EXPECT_EQ(maker->original_quantity(), Quantity{10});
}

TEST_F(BoundaryContractTest, NegativeQuantity_ProducesNoTradeAndNoTradeId) {
    ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_FALSE(matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, -5}).has_value());

    const auto trades = matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().trade_id, TradeId{1});
    EXPECT_EQ(trades->front().quantity, Quantity{10});
}

TEST_F(BoundaryContractTest, NegativeQuantity_DoesNotReserveTheOrderId) {
    ASSERT_FALSE(matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, -5}).has_value());

    const auto accepted = matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10});

    ASSERT_TRUE(accepted.has_value());
    EXPECT_TRUE(order_book.contains(OrderId{1}));
}

TEST_F(BoundaryContractTest, LargeQuantity_RestsIntact) {
    const auto result =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 1'000'000'000});

    ASSERT_TRUE(result.has_value());
    ASSERT_NE(order_book.find(OrderId{1}), nullptr);
    EXPECT_EQ(order_book.find(OrderId{1})->remaining_quantity(), Quantity{1'000'000'000});
}

// Validation precedence, restated for the new field order. Quantity is checked
// before price, and both before the id.
TEST(BoundaryValidatorTest, NegativeQuantityAndPrice_ReportsQuantityFirst) {
    const OrderRequest request{OrderId{1}, Side::Buy, -1, -1};

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

} // namespace
