#include <validation/order_validator.hpp>

#include <gtest/gtest.h>

#include <limits>

namespace {

using namespace ome;

constexpr OrderRequest valid_request() {
    return OrderRequest{OrderId{1}, Side::Buy, 100, Quantity{10}};
}

TEST(OrderValidatorTest, ValidBuyOrder_IsAccepted) {
    const auto result = OrderValidator::validate(valid_request());

    EXPECT_TRUE(result.has_value());
}

TEST(OrderValidatorTest, ValidSellOrder_IsAccepted) {
    OrderRequest request = valid_request();
    request.side = Side::Sell;

    const auto result = OrderValidator::validate(request);

    EXPECT_TRUE(result.has_value());
}

TEST(OrderValidatorTest, ZeroQuantity_IsRejected) {
    OrderRequest request = valid_request();
    request.quantity = Quantity{0};

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, ZeroPrice_IsRejected) {
    OrderRequest request = valid_request();
    request.price = 0;

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

TEST(OrderValidatorTest, NegativePrice_IsRejected) {
    OrderRequest request = valid_request();
    request.price = -5;

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

TEST(OrderValidatorTest, InvalidId_IsRejected) {
    OrderRequest request = valid_request();
    request.id = OrderId::invalid();

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidId);
}

// Boundary cases: the smallest values either side of each rule's threshold.
TEST(OrderValidatorTest, SmallestPositivePrice_IsAccepted) {
    OrderRequest request = valid_request();
    request.price = 1;

    EXPECT_TRUE(OrderValidator::validate(request).has_value());
}

TEST(OrderValidatorTest, SmallestPositiveQuantity_IsAccepted) {
    OrderRequest request = valid_request();
    request.quantity = Quantity{1};

    EXPECT_TRUE(OrderValidator::validate(request).has_value());
}

TEST(OrderValidatorTest, LargestPrice_IsAccepted) {
    OrderRequest request = valid_request();
    request.price = std::numeric_limits<std::int64_t>::max();

    EXPECT_TRUE(OrderValidator::validate(request).has_value());
}

// Documents the current precedence: when several fields are invalid at once,
// quantity is reported first. Pinning this keeps the error surface stable.
TEST(OrderValidatorTest, MultipleViolations_ReportsQuantityFirst) {
    OrderRequest request{OrderId::invalid(), Side::Buy, -1, Quantity{0}};

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, PriceAndIdInvalid_ReportsPriceFirst) {
    OrderRequest request{OrderId::invalid(), Side::Buy, -1, Quantity{10}};

    const auto result = OrderValidator::validate(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

TEST(OrderValidatorTest, ValidationIsPure_RequestIsNotModified) {
    const OrderRequest original = valid_request();
    OrderRequest request = original;

    (void)OrderValidator::validate(request);

    EXPECT_EQ(request.id, original.id);
    EXPECT_EQ(request.side, original.side);
    EXPECT_EQ(request.price, original.price);
    EXPECT_EQ(request.quantity, original.quantity);
}

} // namespace
