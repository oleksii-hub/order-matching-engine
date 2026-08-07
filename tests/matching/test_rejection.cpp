#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <api/order_limits.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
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

    EXPECT_TRUE(book().is_empty(Side::Buy));
    EXPECT_TRUE(book().is_empty(Side::Sell));
}

TEST_F(RejectionTest, NonPositivePriceIsRejected) {
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 0, 10}), OrderError::InvalidPrice));
    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{2, Side::Buy, -5, 10}), OrderError::InvalidPrice));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{3, Side::Buy, int64_min, 10}),
                              OrderError::InvalidPrice));

    EXPECT_TRUE(book().is_empty(Side::Buy));
}

TEST_F(RejectionTest, TheSmallestValidPriceAndQuantityAreAccepted) {
    ASSERT_TRUE(rest(1, Side::Buy, 1, 1));

    EXPECT_EQ(book().best_bid_price(), Price{1});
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
    EXPECT_TRUE(book().is_empty(Side::Buy));
}

TEST_F(RejectionTest, PriceAboveMaxPriceIsRejected) {
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, MaxPrice + 1, 10}),
                              OrderError::PriceOutOfRange));
    EXPECT_TRUE(book().is_empty(Side::Buy));
}

// The limits are inclusive: the largest accepted values must actually trade.
TEST_F(RejectionTest, TheLargestValidPriceAndQuantityAreAccepted) {
    ASSERT_TRUE(rest(1, Side::Sell, MaxPrice, MaxQuantity));

    EXPECT_EQ(book().best_ask_price(), Price{MaxPrice});
    EXPECT_EQ(resting_quantity(book()), MaxQuantity);

    const auto result = submit(2, Side::Buy, MaxPrice, MaxQuantity);

    ASSERT_EQ(result.trades.size(), 1u);
    EXPECT_EQ(result.trades.front().quantity, Quantity{MaxQuantity});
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

    EXPECT_TRUE(book().contains(OrderId{0}));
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

    EXPECT_EQ(book().best_ask_price(), Price{50});
    EXPECT_EQ(resting_quantity(book(), Side::Sell), 100);
    EXPECT_TRUE(book().is_empty(Side::Buy));
}

// The maker's side of it: filling an order retires it from the book but not
// from the id namespace.
TEST_F(RejectionTest, AFilledMakersIdIsStillSpent) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    submit(2, Side::Buy, 50, 10);

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Buy, 40, 10}), OrderError::DuplicateId));
    EXPECT_TRUE(book().is_empty(Side::Buy));
}

// And the taker's side: an order that filled on entry never rested, but it was
// still accepted, so its id is spent just the same.
TEST_F(RejectionTest, AFilledTakersIdIsStillSpent) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    submit(2, Side::Buy, 50, 10);

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{2, Side::Buy, 40, 10}), OrderError::DuplicateId));
}

// Duplicate id outranks the field checks (spec 7.2): a spent id is a protocol
// fault whatever the rest of the request carries.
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

    EXPECT_TRUE(book().contains(OrderId{1}));
}

// --- A rejection is inert ---------------------------------------------------

TEST_F(RejectionTest, ARejectedOrderDoesNotDisturbRestingLiquidity) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 100));

    // Would have crossed, had it been valid.
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{3, Side::Buy, 51, 0}),
                              OrderError::InvalidQuantity));

    EXPECT_EQ(book().best_bid_price(), Price{50});
    EXPECT_EQ(book().best_ask_price(), Price{51});
    EXPECT_EQ(resting_ids(book(), Side::Buy), std::vector{OrderId{1}});
    EXPECT_EQ(resting_ids(book(), Side::Sell), std::vector{OrderId{2}});
}

TEST_F(RejectionTest, ARejectionConsumesNoTradeId) {
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 0}),
                              OrderError::InvalidQuantity));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));

    const auto trades = submit(3, Side::Buy, 50, 10).trades;

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().trade_id, TradeId{1});
}

} // namespace
