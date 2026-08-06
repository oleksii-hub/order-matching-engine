#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using RejectionTest = EngineTest;

constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();

// ---------------------------------------------------------------------------
// Quantity and price
// ---------------------------------------------------------------------------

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
    rest(1, Side::Buy, 1, 1);

    EXPECT_EQ(book().best_bid_price(), Price{1});
    EXPECT_EQ(resting_quantity(book()), 1);
}

TEST_F(RejectionTest, QuantityIsReportedBeforePrice) {
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, -1, -1}),
                              OrderError::InvalidQuantity));
}

// Regression. A negative quantity reaching the matching loop was *subtracted*
// from the maker it matched, increasing that maker's remainder and creating
// liquidity from nothing. The validator is what stops it.
TEST_F(RejectionTest, ANegativeQuantityCannotCreateLiquidity) {
    rest(1, Side::Sell, 50, 10);

    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{2, Side::Buy, 50, -5}),
                              OrderError::InvalidQuantity));

    const auto maker = find_resting(book(), OrderId{1});
    ASSERT_TRUE(maker.has_value());
    EXPECT_EQ(maker->remaining_quantity(), Quantity{10});
    EXPECT_EQ(maker->original_quantity(), Quantity{10});
    EXPECT_EQ(resting_quantity(book()), 10);
}

// Spec 3.1: the id is client-supplied with no reserved values, so 0 is ordinary.
TEST_F(RejectionTest, ZeroIsAnOrdinaryOrderId) {
    rest(0, Side::Sell, 50, 10);

    EXPECT_TRUE(book().contains(OrderId{0}));
}

// ---------------------------------------------------------------------------
// Duplicate ids
// ---------------------------------------------------------------------------

TEST_F(RejectionTest, AnIdBelongingToALiveOrderIsRejected) {
    rest(1, Side::Buy, 50, 10);

    // Side, price and quantity are irrelevant -- the id alone decides.
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 10}),
                              OrderError::DuplicateId));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Sell, 60, 5}),
                              OrderError::DuplicateId));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 40, 999}),
                              OrderError::DuplicateId));
}

TEST_F(RejectionTest, APartiallyFilledOrderStillHoldsItsId) {
    rest(1, Side::Sell, 50, 100);
    submit(2, Side::Buy, 50, 40);

    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Sell, 50, 10}),
                              OrderError::DuplicateId));
}

// Caught before matching, so an order that would have crossed leaves the
// resting side exactly as it was.
TEST_F(RejectionTest, ADuplicateIsRejectedBeforeMatching) {
    rest(1, Side::Sell, 50, 100);

    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, 100}),
                              OrderError::DuplicateId));

    EXPECT_EQ(book().best_ask_price(), Price{50});
    EXPECT_EQ(resting_quantity(book(), Side::Sell), 100);
    EXPECT_TRUE(book().is_empty(Side::Buy));
}

TEST_F(RejectionTest, AFilledIdIsFreeToReuse) {
    rest(1, Side::Sell, 50, 10);
    submit(2, Side::Buy, 50, 10);

    rest(1, Side::Buy, 40, 10);

    EXPECT_EQ(book().best_bid_price(), Price{40});
}

TEST_F(RejectionTest, ARejectedSubmissionDoesNotReserveItsId) {
    ASSERT_TRUE(rejected_with(engine.submit(OrderRequest{1, Side::Buy, 50, -5}),
                              OrderError::InvalidQuantity));

    rest(1, Side::Buy, 50, 10);

    EXPECT_TRUE(book().contains(OrderId{1}));
}

// ---------------------------------------------------------------------------
// A rejection is inert
// ---------------------------------------------------------------------------

TEST_F(RejectionTest, ARejectedOrderDoesNotDisturbRestingLiquidity) {
    rest(1, Side::Buy, 50, 100);
    rest(2, Side::Sell, 51, 100);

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
    rest(2, Side::Sell, 50, 10);

    const auto trades = submit(3, Side::Buy, 50, 10);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().trade_id, TradeId{1});
}

} // namespace
