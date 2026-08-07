#include <api/order_limits.hpp>
#include <validation/order_validator.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

// The one place a raw caller integer is judged. Everything past it is trusted,
// so every rule and every boundary belongs here.
namespace {

using namespace ome;

constexpr OrderRequest valid_request() {
    return OrderRequest{1, Side::Buy, 100, 10};
}

constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();

// --- Accepted ---------------------------------------------------------------

TEST(OrderValidatorTest, AValidBuyOrderIsAccepted) {
    EXPECT_TRUE(validate_order_request(valid_request()).has_value());
}

TEST(OrderValidatorTest, AValidSellOrderIsAccepted) {
    OrderRequest request = valid_request();
    request.side = Side::Sell;

    EXPECT_TRUE(validate_order_request(request).has_value());
}

// No id rule at all: uniqueness is the only one that applies, and it needs
// engine state this validator deliberately lacks. No id value is reserved, so
// zero is as ordinary as any other.
TEST(OrderValidatorTest, AnyIdIsAccepted) {
    OrderRequest request = valid_request();

    request.id = 0;
    EXPECT_TRUE(validate_order_request(request).has_value());

    request.id = std::numeric_limits<std::uint64_t>::max();
    EXPECT_TRUE(validate_order_request(request).has_value());
}

TEST(OrderValidatorTest, ValidationIsPure) {
    const OrderRequest original = valid_request();
    OrderRequest request = original;

    (void)validate_order_request(request);

    EXPECT_EQ(request.id, original.id);
    EXPECT_EQ(request.side, original.side);
    EXPECT_EQ(request.price, original.price);
    EXPECT_EQ(request.quantity, original.quantity);
}

// --- Both edges of every threshold ------------------------------------------
//
// Each rule is checked at the last accepted value and the first rejected one.
// An off-by-one in either direction is invisible to a test that only probes
// the middle of the range.

TEST(OrderValidatorTest, QuantityIsAcceptedFromOneUpToMaxQuantity) {
    OrderRequest request = valid_request();

    request.quantity = 1;
    EXPECT_TRUE(validate_order_request(request).has_value()) << "smallest positive quantity";

    request.quantity = MaxQuantity;
    EXPECT_TRUE(validate_order_request(request).has_value()) << "MaxQuantity itself";
}

TEST(OrderValidatorTest, NonPositiveQuantityIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t quantity : {std::int64_t{0}, std::int64_t{-1}, int64_min}) {
        request.quantity = quantity;

        const auto result = validate_order_request(request);
        ASSERT_FALSE(result.has_value()) << "quantity " << quantity;
        EXPECT_EQ(result.error(), OrderError::InvalidQuantity) << "quantity " << quantity;
    }
}

TEST(OrderValidatorTest, QuantityAboveMaxQuantityIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t quantity : {MaxQuantity + 1, int64_max}) {
        request.quantity = quantity;

        const auto result = validate_order_request(request);
        ASSERT_FALSE(result.has_value()) << "quantity " << quantity;
        EXPECT_EQ(result.error(), OrderError::QuantityOutOfRange) << "quantity " << quantity;
    }
}

TEST(OrderValidatorTest, PriceIsAcceptedFromOneUpToMaxPrice) {
    OrderRequest request = valid_request();

    request.price = 1;
    EXPECT_TRUE(validate_order_request(request).has_value()) << "smallest positive price";

    request.price = MaxPrice;
    EXPECT_TRUE(validate_order_request(request).has_value()) << "MaxPrice itself";
}

TEST(OrderValidatorTest, NonPositivePriceIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t price : {std::int64_t{0}, std::int64_t{-5}, int64_min}) {
        request.price = price;

        const auto result = validate_order_request(request);
        ASSERT_FALSE(result.has_value()) << "price " << price;
        EXPECT_EQ(result.error(), OrderError::InvalidPrice) << "price " << price;
    }
}

TEST(OrderValidatorTest, PriceAboveMaxPriceIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t price : {MaxPrice + 1, int64_max}) {
        request.price = price;

        const auto result = validate_order_request(request);
        ASSERT_FALSE(result.has_value()) << "price " << price;
        EXPECT_EQ(result.error(), OrderError::PriceOutOfRange) << "price " << price;
    }
}

// --- Precedence ------------------------------------------------------------
//
// Fixed rather than incidental, so the reference model can be compared to the
// engine rejection-for-rejection when a request breaks several rules at once.

TEST(OrderValidatorTest, QuantityIsReportedBeforePrice) {
    const OrderRequest request{0, Side::Buy, -1, 0};

    const auto result = validate_order_request(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, AnInvalidQuantityIsReportedBeforeAnOutOfRangeOne) {
    const OrderRequest request{0, Side::Buy, MaxPrice + 1, 0};

    const auto result = validate_order_request(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, AnOutOfRangeQuantityIsReportedBeforeAnyPriceFault) {
    const OrderRequest request{0, Side::Buy, -1, MaxQuantity + 1};

    const auto result = validate_order_request(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::QuantityOutOfRange);
}

TEST(OrderValidatorTest, AnInvalidPriceIsReportedBeforeAnOutOfRangeOne) {
    OrderRequest request = valid_request();
    request.price = -1;

    const auto result = validate_order_request(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

} // namespace
