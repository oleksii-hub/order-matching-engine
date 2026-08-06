#include <validation/order_validator.hpp>

#include <gtest/gtest.h>

#include <limits>

namespace {

using namespace ome;

constexpr OrderRequest valid_request() {
    return OrderRequest{1, Side::Buy, 100, 10};
}

TEST(OrderValidatorTest, ValidBuyOrder_IsAccepted) {
    const auto result = validate(valid_request());

    EXPECT_TRUE(result.has_value());
}

TEST(OrderValidatorTest, ValidSellOrder_IsAccepted) {
    OrderRequest request = valid_request();
    request.side = Side::Sell;

    const auto result = validate(request);

    EXPECT_TRUE(result.has_value());
}

TEST(OrderValidatorTest, ZeroQuantity_IsRejected) {
    OrderRequest request = valid_request();
    request.quantity = 0;

    const auto result = validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, ZeroPrice_IsRejected) {
    OrderRequest request = valid_request();
    request.price = 0;

    const auto result = validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

TEST(OrderValidatorTest, NegativePrice_IsRejected) {
    OrderRequest request = valid_request();
    request.price = -5;

    const auto result = validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

// The validator has no id rule at all: uniqueness (spec 3.2) is the only one
// that applies, and it needs engine state this validator deliberately lacks.
TEST(OrderValidatorTest, AnyIdIsAccepted) {
    OrderRequest request = valid_request();

    request.id = 0;
    EXPECT_TRUE(validate(request).has_value());

    request.id = std::numeric_limits<std::uint64_t>::max();
    EXPECT_TRUE(validate(request).has_value());
}

// Boundary cases: the smallest values either side of each rule's threshold.
TEST(OrderValidatorTest, SmallestPositivePrice_IsAccepted) {
    OrderRequest request = valid_request();
    request.price = 1;

    EXPECT_TRUE(validate(request).has_value());
}

TEST(OrderValidatorTest, SmallestPositiveQuantity_IsAccepted) {
    OrderRequest request = valid_request();
    request.quantity = 1;

    EXPECT_TRUE(validate(request).has_value());
}

TEST(OrderValidatorTest, LargestPrice_IsAccepted) {
    OrderRequest request = valid_request();
    request.price = std::numeric_limits<std::int64_t>::max();

    EXPECT_TRUE(validate(request).has_value());
}

// Documents the current precedence: when several fields are invalid at once,
// quantity is reported first. Pinning this keeps the error surface stable.
TEST(OrderValidatorTest, MultipleViolations_ReportsQuantityFirst) {
    OrderRequest request{0, Side::Buy, -1, 0};

    const auto result = validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, PriceAndIdInvalid_ReportsPriceFirst) {
    OrderRequest request{0, Side::Buy, -1, 10};

    const auto result = validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

TEST(OrderValidatorTest, ValidationIsPure_RequestIsNotModified) {
    const OrderRequest original = valid_request();
    OrderRequest request = original;

    (void)validate(request);

    EXPECT_EQ(request.id, original.id);
    EXPECT_EQ(request.side, original.side);
    EXPECT_EQ(request.price, original.price);
    EXPECT_EQ(request.quantity, original.quantity);
}

} // namespace
