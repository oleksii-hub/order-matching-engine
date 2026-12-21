#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using CancelTest = EngineTest;

// --- Refused: the id names no live order ------------------------------------

TEST_F(CancelTest, CancelOnAnEmptyBookIsRejected) {
    EXPECT_TRUE(rejected_with(engine.cancel(1), OrderError::UnknownOrder));
}

TEST_F(CancelTest, CancelOfANeverSubmittedIdIsRejected) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));

    EXPECT_TRUE(rejected_with(engine.cancel(99), OrderError::UnknownOrder));
}

TEST_F(CancelTest, CancellingTwiceIsRejectedTheSecondTime) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(engine.cancel(1).has_value());

    EXPECT_TRUE(rejected_with(engine.cancel(1), OrderError::UnknownOrder));
}

TEST_F(CancelTest, CancelOfAFullyFilledMakerIsRejected) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    submit(2, Side::Buy, 50, 100);

    EXPECT_TRUE(rejected_with(engine.cancel(1), OrderError::UnknownOrder));
}

// A taker that fills completely never rests, so it was never cancellable --
// even though it was accepted a moment earlier.
TEST_F(CancelTest, CancelOfAFullyFilledTakerIsRejected) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    submit(2, Side::Buy, 50, 100);

    EXPECT_TRUE(rejected_with(engine.cancel(2), OrderError::UnknownOrder));
}

TEST_F(CancelTest, ARejectedCancelLeavesTheBookUntouched) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 100));

    ASSERT_FALSE(engine.cancel(99).has_value());

    EXPECT_EQ(resting_ids(book(), Side::Buy), std::vector{OrderId{1}});
    EXPECT_EQ(resting_ids(book(), Side::Sell), std::vector{OrderId{2}});
    EXPECT_TRUE(book_invariants_hold(book()));
}

// --- Accepted ---------------------------------------------------------------

TEST_F(CancelTest, CancelRemovesTheOrderAndReportsItsQuantity) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));

    const auto removed = engine.cancel(1);

    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, Quantity{100});
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_FALSE(contains(book(), OrderId{1}));
}

// Conservation is only checkable from outside because cancel reports what it
// withdrew.
TEST_F(CancelTest, CancelReportsOnlyTheUnfilledRemainder) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    submit(2, Side::Buy, 50, 40);

    const auto removed = engine.cancel(1);

    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, Quantity{60});
}

// The behavioural point: the liquidity is gone, so an order that would have
// crossed it now finds nothing.
TEST_F(CancelTest, ACancelledOrderNoLongerMatches) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    ASSERT_TRUE(engine.cancel(1).has_value());

    EXPECT_TRUE(submit(2, Side::Buy, 50, 100).trades().empty());
    EXPECT_EQ(best_bid_price(book()), Price{50});
}

TEST_F(CancelTest, CancelWorksOnEitherSide) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 100));

    ASSERT_TRUE(engine.cancel(1).has_value());
    ASSERT_TRUE(engine.cancel(2).has_value());

    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// Cancelling frees the liquidity, not the identifier. Were the id reusable, a
// later cancel naming it could silently remove whichever order inherited it.
TEST_F(CancelTest, ACancelledIdIsStillSpent) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(engine.cancel(1).has_value());

    EXPECT_TRUE(
        rejected_with(engine.submit(OrderRequest{1, Side::Sell, 60, 20}), OrderError::DuplicateId));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// --- Queue position: cancelling disturbs no other order --------------------

TEST_F(CancelTest, CancellingTheFrontPromotesTheNextArrival) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 50, 10));

    ASSERT_TRUE(engine.cancel(1).has_value());

    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{2}, OrderId{3}}));
    EXPECT_EQ(book().best_order(Side::Sell)->id, OrderId{2});
}

TEST_F(CancelTest, CancellingFromTheMiddleClosesTheGap) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 50, 10));

    ASSERT_TRUE(engine.cancel(2).has_value());

    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{1}, OrderId{3}}));
}

TEST_F(CancelTest, CancellingTheLastOrderAtALevelRemovesTheLevel) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));

    ASSERT_TRUE(engine.cancel(1).has_value());

    EXPECT_TRUE(orders_at(book(), Side::Sell, Price{50}).empty());
    EXPECT_EQ(level_prices(book(), Side::Sell), std::vector{Price{51}});
    EXPECT_EQ(best_ask_price(book()), Price{51});
}

TEST_F(CancelTest, CancellingOneLevelLeavesOthersIntact) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 49, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 48, 10));

    ASSERT_TRUE(engine.cancel(2).has_value());

    EXPECT_EQ(level_prices(book(), Side::Buy), (std::vector{Price{50}, Price{48}}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

} // namespace
