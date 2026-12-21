#include <support/describe.hpp>
#include <support/engine_fixture.hpp>
#include <support/requests.hpp>

#include <api/order_limits.hpp>
#include <core/order_type.hpp>
#include <core/time_in_force.hpp>
#include <validation/order_validator.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <optional>

// The one place a raw caller integer is judged. Everything past it is trusted,
// so every rule and every boundary belongs here.
namespace {

using namespace ome;
using namespace ome::test_support;

constexpr OrderRequest valid_request() {
    return OrderRequest{1, Side::Buy, 100, 10};
}

constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();

// --- Accepted ---------------------------------------------------------------

TEST(OrderValidatorTest, AValidBuyOrderIsAccepted) {
    EXPECT_TRUE(OrderValidator::parse_submit(valid_request()).has_value());
}

TEST(OrderValidatorTest, AValidSellOrderIsAccepted) {
    OrderRequest request = valid_request();
    request.side = Side::Sell;

    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value());
}

// No id rule at all: uniqueness is the only one that applies, and it needs
// engine state this validator deliberately lacks. No id value is reserved, so
// zero is as ordinary as any other.
TEST(OrderValidatorTest, AnyIdIsAccepted) {
    OrderRequest request = valid_request();

    request.id = 0;
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value());

    request.id = std::numeric_limits<std::uint64_t>::max();
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value());
}

TEST(OrderValidatorTest, ValidationIsPure) {
    const OrderRequest original = valid_request();
    OrderRequest request = original;

    (void)OrderValidator::parse_submit(request);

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
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value()) << "smallest positive quantity";

    request.quantity = MaxQuantity;
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value()) << "MaxQuantity itself";
}

TEST(OrderValidatorTest, NonPositiveQuantityIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t quantity : {std::int64_t{0}, std::int64_t{-1}, int64_min}) {
        request.quantity = quantity;

        const auto result = OrderValidator::parse_submit(request);
        ASSERT_FALSE(result.has_value()) << "quantity " << quantity;
        EXPECT_EQ(result.error(), OrderError::InvalidQuantity) << "quantity " << quantity;
    }
}

TEST(OrderValidatorTest, QuantityAboveMaxQuantityIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t quantity : {MaxQuantity + 1, int64_max}) {
        request.quantity = quantity;

        const auto result = OrderValidator::parse_submit(request);
        ASSERT_FALSE(result.has_value()) << "quantity " << quantity;
        EXPECT_EQ(result.error(), OrderError::QuantityOutOfRange) << "quantity " << quantity;
    }
}

TEST(OrderValidatorTest, PriceIsAcceptedFromOneUpToMaxPrice) {
    OrderRequest request = valid_request();

    request.price = 1;
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value()) << "smallest positive price";

    request.price = MaxPrice;
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value()) << "MaxPrice itself";
}

TEST(OrderValidatorTest, NonPositivePriceIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t price : {std::int64_t{0}, std::int64_t{-5}, int64_min}) {
        request.price = price;

        const auto result = OrderValidator::parse_submit(request);
        ASSERT_FALSE(result.has_value()) << "price " << price;
        EXPECT_EQ(result.error(), OrderError::InvalidPrice) << "price " << price;
    }
}

TEST(OrderValidatorTest, PriceAboveMaxPriceIsRejected) {
    OrderRequest request = valid_request();

    for (const std::int64_t price : {MaxPrice + 1, int64_max}) {
        request.price = price;

        const auto result = OrderValidator::parse_submit(request);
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

    const auto result = OrderValidator::parse_submit(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, AnInvalidQuantityIsReportedBeforeAnOutOfRangeOne) {
    const OrderRequest request{0, Side::Buy, MaxPrice + 1, 0};

    const auto result = OrderValidator::parse_submit(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidQuantity);
}

TEST(OrderValidatorTest, AnOutOfRangeQuantityIsReportedBeforeAnyPriceFault) {
    const OrderRequest request{0, Side::Buy, -1, MaxQuantity + 1};

    const auto result = OrderValidator::parse_submit(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::QuantityOutOfRange);
}

TEST(OrderValidatorTest, AnInvalidPriceIsReportedBeforeAnOutOfRangeOne) {
    OrderRequest request = valid_request();
    request.price = -1;

    const auto result = OrderValidator::parse_submit(request);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::InvalidPrice);
}

// --- Order type and time in force ------------------------------------------

TEST(OrderValidatorTest, ALimitOrderWithoutATimeInForceIsParsedAsGtc) {
    const auto parsed = OrderValidator::parse_submit(valid_request());

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->side(), Side::Buy);
    EXPECT_EQ(parsed->limit_price(), Price{100});
    EXPECT_EQ(parsed->quantity(), Quantity{10});
    EXPECT_EQ(parsed->time_in_force(), Gtc);
}

TEST(OrderValidatorTest, AMarketOrderWithoutATimeInForceIsParsedAsIoc) {
    OrderRequest request = market(1, Side::Sell, 10, Ioc);
    request.time_in_force = std::nullopt;

    const auto parsed = OrderValidator::parse_submit(request);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->side(), Side::Sell);
    EXPECT_EQ(parsed->limit_price(), std::nullopt);
    EXPECT_EQ(parsed->quantity(), Quantity{10});
    EXPECT_EQ(parsed->time_in_force(), Ioc);
}

TEST(OrderValidatorTest, EveryLegalTypeAndTimeInForceIsKeptAsGiven) {
    for (const OrderRequest& request :
         {limit(1, Side::Buy, 100, 10, Gtc), limit(1, Side::Buy, 100, 10, Ioc),
          limit(1, Side::Buy, 100, 10, Fok), market(1, Side::Buy, 10, Ioc),
          market(1, Side::Buy, 10, Fok)}) {
        const auto parsed = OrderValidator::parse_submit(request);

        ASSERT_TRUE(parsed.has_value()) << describe(request);
        EXPECT_EQ(parsed->time_in_force(), request.time_in_force) << describe(request);
        EXPECT_EQ(parsed->limit_price().has_value(), request.type == OrderType::Limit)
            << describe(request);
    }
}

// A market order can never rest, so it can never be good-till-cancel.
TEST(OrderValidatorTest, AMarketGtcOrderIsRejected) {
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(market(1, Side::Buy, 10, Gtc)),
                              OrderError::InvalidOrderTypeTimeInForce));
}

// Every enumerated field is untrusted input: a value outside the enumeration
// is rejected, not trusted.
TEST(OrderValidatorTest, AnUnknownSideIsRejected) {
    for (const Side side : {Side{}, static_cast<Side>(3), static_cast<Side>(255)}) {
        OrderRequest request = valid_request();
        request.side = side;

        EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request), OrderError::InvalidSide))
            << "side " << static_cast<int>(side);
    }
}

TEST(OrderValidatorTest, AnUnknownOrderTypeIsRejected) {
    for (const OrderType type : {OrderType{}, static_cast<OrderType>(3)}) {
        OrderRequest request = valid_request();
        request.type = type;

        EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request),
                                  OrderError::InvalidOrderTypeTimeInForce))
            << "type " << static_cast<int>(type);
    }
}

TEST(OrderValidatorTest, AnUnknownTimeInForceIsRejected) {
    for (const TimeInForce tif : {TimeInForce{}, static_cast<TimeInForce>(4)}) {
        OrderRequest request = valid_request();
        request.time_in_force = tif;

        EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request),
                                  OrderError::InvalidOrderTypeTimeInForce))
            << "time in force " << static_cast<int>(tif);
    }
}

TEST(OrderValidatorTest, ALimitOrderWithoutAPriceIsRejected) {
    for (const TimeInForce tif : {Gtc, Ioc, Fok}) {
        OrderRequest request = limit(1, Side::Buy, 100, 10, tif);
        request.price = std::nullopt;

        EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request),
                                  OrderError::LimitOrderRequiresPrice))
            << name_of(tif);
    }
}

// Whatever the price, valid or not: a market order may not carry one at all.
TEST(OrderValidatorTest, AMarketOrderCarryingAnyPriceIsRejected) {
    for (const std::int64_t price : {std::int64_t{100}, std::int64_t{-1}, MaxPrice + 1}) {
        OrderRequest request = market(1, Side::Buy, 10, Ioc);
        request.price = price;

        EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request),
                                  OrderError::MarketOrderCarriesPrice))
            << "price " << price;
    }
}

TEST(OrderValidatorTest, AMarketOrderIsBoundByQuantityOnly) {
    EXPECT_TRUE(OrderValidator::parse_submit(market(1, Side::Buy, MaxQuantity, Ioc)).has_value());
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_submit(market(1, Side::Buy, MaxQuantity + 1, Ioc)),
                      OrderError::QuantityOutOfRange));
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(market(1, Side::Buy, 0, Fok)),
                              OrderError::InvalidQuantity));
}

// --- Replacements -----------------------------------------------------------

TEST(OrderValidatorTest, AGtcLimitReplacementIsParsed) {
    const auto parsed = OrderValidator::parse_replacement(limit(1, Side::Sell, 100, 10, Gtc));

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->side(), Side::Sell);
    EXPECT_EQ(parsed->price(), Price{100});
    EXPECT_EQ(parsed->quantity(), Quantity{10});
}

// Only a GTC limit order describes a resting order's new shape.
TEST(OrderValidatorTest, AReplacementThatIsNotAGtcLimitOrderIsRejected) {
    OrderRequest priced_market = market(1, Side::Buy, 10, Ioc);
    priced_market.price = 100;

    for (const OrderRequest& request :
         {limit(1, Side::Buy, 100, 10, Ioc), limit(1, Side::Buy, 100, 10, Fok),
          market(1, Side::Buy, 10, Ioc), market(1, Side::Buy, 10, Fok),
          market(1, Side::Buy, 10, Gtc), priced_market}) {
        EXPECT_TRUE(rejected_with(OrderValidator::parse_replacement(request),
                                  OrderError::InvalidOrderTypeTimeInForce))
            << describe(request);
    }
}

TEST(OrderValidatorTest, AReplacementsFieldsAreJudgedAsASubmissionsAre) {
    const OrderRequest valid = limit(1, Side::Buy, 100, 10, Gtc);
    const auto with = [&valid](auto&& change) {
        OrderRequest request = valid;
        change(request);
        return OrderValidator::parse_replacement(request);
    };

    EXPECT_TRUE(rejected_with(with([](auto& r) { r.side = Side{}; }), OrderError::InvalidSide));
    EXPECT_TRUE(rejected_with(with([](auto& r) { r.price = std::nullopt; }),
                              OrderError::LimitOrderRequiresPrice));
    EXPECT_TRUE(rejected_with(with([](auto& r) { r.quantity = 0; }), OrderError::InvalidQuantity));
    EXPECT_TRUE(rejected_with(with([](auto& r) { r.quantity = MaxQuantity + 1; }),
                              OrderError::QuantityOutOfRange));
    EXPECT_TRUE(rejected_with(with([](auto& r) { r.price = 0; }), OrderError::InvalidPrice));
    EXPECT_TRUE(
        rejected_with(with([](auto& r) { r.price = MaxPrice + 1; }), OrderError::PriceOutOfRange));
    EXPECT_TRUE(with([](auto& r) { r.quantity = MaxQuantity; }).has_value());
    EXPECT_TRUE(with([](auto& r) { r.price = MaxPrice; }).has_value());
}

// Side change and the executed quantity need the original order, which the
// validator never sees.
TEST(OrderValidatorTest, AReplacementIsParsedWithoutReferenceToTheOriginal) {
    EXPECT_TRUE(OrderValidator::parse_replacement(limit(1, Side::Buy, 100, 1, Gtc)).has_value());
    EXPECT_TRUE(OrderValidator::parse_replacement(limit(1, Side::Sell, 100, 1, Gtc)).has_value());
}

// --- Precedence across every field rule ------------------------------------
//
// One request breaking every field rule, repaired one fault at a time: each
// repair must expose exactly the next reason in the defined order.

TEST(OrderValidatorTest, SubmitFieldFaultsAreReportedInPrecedenceOrder) {
    OrderRequest request{.id = 1,
                         .side = Side{},
                         .price = std::nullopt,
                         .quantity = 0,
                         .type = OrderType::Market,
                         .time_in_force = Gtc};

    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request), OrderError::InvalidSide));
    request.side = Side::Buy;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request),
                              OrderError::InvalidOrderTypeTimeInForce));
    request.type = OrderType::Limit;
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_submit(request), OrderError::LimitOrderRequiresPrice));
    request.price = -1;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request), OrderError::InvalidQuantity));
    request.quantity = MaxQuantity + 1;
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_submit(request), OrderError::QuantityOutOfRange));
    request.quantity = 10;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request), OrderError::InvalidPrice));
    request.price = MaxPrice + 1;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request), OrderError::PriceOutOfRange));
    request.price = 100;
    EXPECT_TRUE(OrderValidator::parse_submit(request).has_value());
}

TEST(OrderValidatorTest, APriceOnAMarketOrderOutranksItsQuantityFaults) {
    OrderRequest request = market(1, Side::Buy, 0, Ioc);
    request.price = -1;

    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_submit(request), OrderError::MarketOrderCarriesPrice));
    request.price = std::nullopt;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_submit(request), OrderError::InvalidQuantity));
}

TEST(OrderValidatorTest, ReplacementFieldFaultsAreReportedInPrecedenceOrder) {
    OrderRequest request{.id = 1,
                         .side = Side{},
                         .price = std::nullopt,
                         .quantity = 0,
                         .type = OrderType::Limit,
                         .time_in_force = Ioc};

    EXPECT_TRUE(rejected_with(OrderValidator::parse_replacement(request), OrderError::InvalidSide));
    request.side = Side::Sell;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_replacement(request),
                              OrderError::InvalidOrderTypeTimeInForce));
    request.time_in_force = Gtc;
    EXPECT_TRUE(rejected_with(OrderValidator::parse_replacement(request),
                              OrderError::LimitOrderRequiresPrice));
    request.price = 0;
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_replacement(request), OrderError::InvalidQuantity));
    request.quantity = MaxQuantity + 1;
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_replacement(request), OrderError::QuantityOutOfRange));
    request.quantity = 10;
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_replacement(request), OrderError::InvalidPrice));
    request.price = MaxPrice + 1;
    EXPECT_TRUE(
        rejected_with(OrderValidator::parse_replacement(request), OrderError::PriceOutOfRange));
    request.price = 100;
    EXPECT_TRUE(OrderValidator::parse_replacement(request).has_value());
}

} // namespace
