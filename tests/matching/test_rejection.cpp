#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>
#include <support/requests.hpp>

#include <api/order_limits.hpp>
#include <core/order_type.hpp>
#include <core/time_in_force.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using RejectionTest = EngineTest;

constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();

// --- Malformed quantity and price -------------------------------------------

TEST_F(RejectionTest, NonPositiveQuantityIsRejected) {
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Sell, 100, 0}),
                              OrderError::InvalidQuantity));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{2, Side::Sell, 100, -5}),
                              OrderError::InvalidQuantity));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{3, Side::Sell, 100, int64_min}),
                              OrderError::InvalidQuantity));

    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

TEST_F(RejectionTest, NonPositivePriceIsRejected) {
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 0, 10}), OrderError::InvalidPrice));
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{2, Side::Buy, -5, 10}), OrderError::InvalidPrice));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{3, Side::Buy, int64_min, 10}),
                              OrderError::InvalidPrice));

    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

TEST_F(RejectionTest, TheSmallestValidPriceAndQuantityAreAccepted) {
    ASSERT_TRUE(rest(1, Side::Buy, 1, 1));

    EXPECT_EQ(best_bid_price(book()), Price{1});
    EXPECT_EQ(resting_quantity(book()), 1);
}

TEST_F(RejectionTest, QuantityIsReportedBeforePrice) {
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, -1, -1}),
                              OrderError::InvalidQuantity));
}

// The published limits must be enforced, not merely defined: these check the
// boundary is wired through submit, not only through the validator alone.
TEST_F(RejectionTest, QuantityAboveMaxQuantityIsRejected) {
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, MaxQuantity + 1}),
                              OrderError::QuantityOutOfRange));
    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

TEST_F(RejectionTest, PriceAboveMaxPriceIsRejected) {
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, MaxPrice + 1, 10}),
                              OrderError::PriceOutOfRange));
    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

// The limits are inclusive: the largest accepted values must actually trade.
TEST_F(RejectionTest, TheLargestValidPriceAndQuantityAreAccepted) {
    ASSERT_TRUE(rest(1, Side::Sell, MaxPrice, MaxQuantity));

    EXPECT_EQ(best_ask_price(book()), Price{MaxPrice});
    EXPECT_EQ(resting_quantity(book()), MaxQuantity);

    const auto result = submit(2, Side::Buy, MaxPrice, MaxQuantity);

    ASSERT_EQ(result.trades().size(), 1u);
    EXPECT_EQ(result.trades().front().quantity, Quantity{MaxQuantity});
    EXPECT_EQ(result.outcome(), SubmitOutcome::FullyFilled);
}

// Regression. A negative quantity reaching the matching loop was *subtracted*
// from the maker it matched, increasing that maker's remainder and creating
// liquidity from nothing. The validator is what stops it.
TEST_F(RejectionTest, ANegativeQuantityCannotCreateLiquidity) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));

    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{2, Side::Buy, 50, -5}),
                              OrderError::InvalidQuantity));

    const auto maker = find_resting(book(), OrderId{1});
    ASSERT_TRUE(maker.has_value());
    EXPECT_EQ(maker->remaining_quantity(), Quantity{10});
    EXPECT_EQ(maker->original_quantity(), Quantity{10});
    EXPECT_EQ(resting_quantity(book()), 10);
}

// Ids are client-supplied with no reserved values, so 0 is ordinary.
TEST_F(RejectionTest, ZeroIsAnOrdinaryOrderId) {
    ASSERT_TRUE(rest(0, Side::Sell, 50, 10));

    EXPECT_TRUE(contains(book(), OrderId{0}));
}

// --- Duplicate ids ----------------------------------------------------------

TEST_F(RejectionTest, AnIdBelongingToALiveOrderIsRejected) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));

    // Side, price and quantity are irrelevant -- the id alone decides.
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 10}), OrderError::DuplicateId));
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Sell, 60, 5}), OrderError::DuplicateId));
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 40, 999}), OrderError::DuplicateId));
}

TEST_F(RejectionTest, APartiallyFilledOrderStillHoldsItsId) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    submit(2, Side::Buy, 50, 40);

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Sell, 50, 10}), OrderError::DuplicateId));
}

// Caught before matching, so an order that would have crossed leaves the
// resting side exactly as it was.
TEST_F(RejectionTest, ADuplicateIsRejectedBeforeMatching) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    ASSERT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 100}), OrderError::DuplicateId));

    EXPECT_EQ(best_ask_price(book()), Price{50});
    EXPECT_EQ(resting_quantity(book(), Side::Sell), 100);
    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

// The maker's side of it: filling an order retires it from the book but not
// from the id namespace.
TEST_F(RejectionTest, AFilledMakersIdIsStillSpent) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    submit(2, Side::Buy, 50, 10);

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 40, 10}), OrderError::DuplicateId));
    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

// And the taker's side: an order that filled on entry never rested, but it was
// still accepted, so its id is spent just the same.
TEST_F(RejectionTest, AFilledTakersIdIsStillSpent) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    submit(2, Side::Buy, 50, 10);

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{2, Side::Buy, 40, 10}), OrderError::DuplicateId));
}

// Duplicate id outranks the field checks: a spent id is a protocol fault
// whatever the rest of the request carries.
TEST_F(RejectionTest, ADuplicateIdOutranksFieldValidation) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 0}), OrderError::DuplicateId));
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, -1, 10}), OrderError::DuplicateId));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, MaxQuantity + 1}),
                              OrderError::DuplicateId));
}

// The counterweight to the rule above: an id is spent by *acceptance*, not by
// mention. A caller whose request bounced may correct it and retry.
TEST_F(RejectionTest, ARejectedSubmissionDoesNotSpendItsId) {
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, -5}),
                              OrderError::InvalidQuantity));
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, MaxQuantity + 1}),
                              OrderError::QuantityOutOfRange));
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, MaxPrice + 1, 10}),
                              OrderError::PriceOutOfRange));

    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));

    EXPECT_TRUE(contains(book(), OrderId{1}));
}

// --- A rejection is inert ---------------------------------------------------

TEST_F(RejectionTest, ARejectedOrderDoesNotDisturbRestingLiquidity) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 100));

    // Would have crossed, had it been valid.
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{3, Side::Buy, 51, 0}),
                              OrderError::InvalidQuantity));

    EXPECT_EQ(best_bid_price(book()), Price{50});
    EXPECT_EQ(best_ask_price(book()), Price{51});
    EXPECT_EQ(resting_ids(book(), Side::Buy), std::vector{OrderId{1}});
    EXPECT_EQ(resting_ids(book(), Side::Sell), std::vector{OrderId{2}});
}

TEST_F(RejectionTest, ARejectionConsumesNoTradeId) {
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 0}),
                              OrderError::InvalidQuantity));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));

    const auto trades = submit(3, Side::Buy, 50, 10).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().trade_id, TradeId{1});
}

// --- Enumerated fields ------------------------------------------------------

TEST_F(RejectionTest, ASideOutsideBuyAndSellIsRejectedOnSubmit) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    for (const Side side : {Side{}, static_cast<Side>(3)}) {
        OrderRequest request = limit(2, Side::Buy, 50, 10, Gtc);
        request.side = side;
        EXPECT_TRUE(rejected_with(engine.submit(request), OrderError::InvalidSide))
            << "side " << static_cast<int>(side);
    }

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

// An invalid side is a malformed field, so it is never mistaken for a change
// of side, which can only be judged against a valid one.
TEST_F(RejectionTest, ASideOutsideBuyAndSellIsRejectedOnReplaceNeverAsASideChange) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    for (const Side side : {Side{}, static_cast<Side>(3)}) {
        ReplaceRequest request = replace_of(1, 2, Side::Sell, 50, 10);
        request.replacement.side = side;
        EXPECT_TRUE(rejected_with(engine.replace(request), OrderError::InvalidSide))
            << "side " << static_cast<int>(side);
    }

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

TEST_F(RejectionTest, AnUnknownOrderTypeOrTimeInForceIsRejected) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    OrderRequest unknown_type = limit(2, Side::Buy, 50, 10, Gtc);
    unknown_type.type = OrderType{};
    EXPECT_TRUE(
        rejected_with(engine.submit(unknown_type), OrderError::InvalidOrderTypeTimeInForce));

    OrderRequest unknown_tif = limit(2, Side::Buy, 50, 10, Gtc);
    unknown_tif.time_in_force = static_cast<TimeInForce>(9);
    EXPECT_TRUE(rejected_with(engine.submit(unknown_tif), OrderError::InvalidOrderTypeTimeInForce));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

// --- Precedence through the engine ------------------------------------------
//
// A request that breaks every rule at once, repaired one fault at a time. Each
// repair must expose exactly the next reason in the defined order, and every
// one of those rejections must leave the book as it was.

TEST_F(RejectionTest, SubmitFaultsAreReportedInPrecedenceOrder) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    OrderRequest request{.id = 1,
                         .side = Side{},
                         .price = std::nullopt,
                         .quantity = 0,
                         .type = OrderType::Market,
                         .time_in_force = Gtc};

    const auto expect_next = [&](OrderError expected) {
        EXPECT_TRUE(rejected_with(engine.submit(request), expected)) << describe(request);
        EXPECT_TRUE(unchanged_since(before)) << describe(request);
    };

    expect_next(OrderError::DuplicateId);
    request.id = 2;
    expect_next(OrderError::InvalidSide);
    request.side = Side::Buy;
    expect_next(OrderError::InvalidOrderTypeTimeInForce);
    request.type = OrderType::Limit;
    expect_next(OrderError::LimitOrderRequiresPrice);
    request.price = -1;
    expect_next(OrderError::InvalidQuantity);
    request.quantity = MaxQuantity + 1;
    expect_next(OrderError::QuantityOutOfRange);
    request.quantity = 10;
    expect_next(OrderError::InvalidPrice);
    request.price = MaxPrice + 1;
    expect_next(OrderError::PriceOutOfRange);
    request.price = 40;

    EXPECT_TRUE(rest(request));
}

TEST_F(RejectionTest, AMarketOrdersPriceIsReportedBeforeItsQuantity) {
    OrderRequest request = market(1, Side::Buy, 0, Ioc);
    request.price = 50;

    EXPECT_TRUE(rejected_with(engine.submit(request), OrderError::MarketOrderCarriesPrice));
    EXPECT_FALSE(is_spent(1));
}

TEST_F(RejectionTest, ReplaceFaultsAreReportedInPrecedenceOrder) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    submit(limit(2, Side::Buy, 50, 4, Gtc));
    ASSERT_EQ(remaining_of(1), 6);
    const BookSnapshot before = snapshot();

    ReplaceRequest request{.original_id = 99,
                           .replacement = {.id = 2,
                                           .side = Side{},
                                           .price = std::nullopt,
                                           .quantity = 0,
                                           .type = OrderType::Market,
                                           .time_in_force = Ioc}};

    const auto expect_next = [&](OrderError expected) {
        EXPECT_TRUE(rejected_with(engine.replace(request), expected)) << describe(request);
        EXPECT_TRUE(unchanged_since(before)) << describe(request);
    };

    expect_next(OrderError::DuplicateId);
    request.replacement.id = 3;
    expect_next(OrderError::UnknownOriginalOrder);
    request.original_id = 1;
    expect_next(OrderError::InvalidSide);
    request.replacement.side = Side::Buy;
    expect_next(OrderError::InvalidOrderTypeTimeInForce);
    request.replacement.type = OrderType::Limit;
    request.replacement.time_in_force = Gtc;
    expect_next(OrderError::LimitOrderRequiresPrice);
    request.replacement.price = 0;
    expect_next(OrderError::InvalidQuantity);
    request.replacement.quantity = MaxQuantity + 1;
    expect_next(OrderError::QuantityOutOfRange);
    request.replacement.quantity = 4;
    expect_next(OrderError::InvalidPrice);
    request.replacement.price = MaxPrice + 1;
    expect_next(OrderError::PriceOutOfRange);
    request.replacement.price = 50;
    expect_next(OrderError::SideChangeOnReplace);
    request.replacement.side = Side::Sell;
    expect_next(OrderError::ReplaceQuantityBelowExecuted);
    request.replacement.quantity = 5;

    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 6,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 1}}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// A market order carrying a price is first of all not a GTC limit order, which
// is the only shape a replacement may take.
TEST_F(RejectionTest, OnReplaceTheOrderTypeIsReportedBeforeAMarketPrice) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));

    ReplaceRequest request{1, market(2, Side::Sell, 10, Ioc)};
    request.replacement.price = 50;

    EXPECT_TRUE(rejected_with(engine.replace(request), OrderError::InvalidOrderTypeTimeInForce));
}

// Cancel has its own reason for an id that is not live, distinct from the one
// replace uses for its original.
TEST_F(RejectionTest, CancelAndReplaceReportAMissingOrderDifferently) {
    EXPECT_TRUE(rejected_with(engine.cancel(1), OrderError::UnknownOrder));
    EXPECT_TRUE(rejected_with(engine.replace(replace_of(1, 2, Side::Buy, 50, 10)),
                              OrderError::UnknownOriginalOrder));
}

} // namespace
