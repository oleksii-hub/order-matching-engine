#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using CancelTest = EngineTest;

// ---------------------------------------------------------------------------
// Refused: the id names no live order
// ---------------------------------------------------------------------------

TEST_F(CancelTest, CancelOnAnEmptyBookIsRejected) {
    EXPECT_TRUE(rejected_with(engine.cancel(OrderId{1}), OrderError::UnknownOrder));
}

TEST_F(CancelTest, CancelOfANeverSubmittedIdIsRejected) {
    rest(1, Side::Buy, 50, 100);

    EXPECT_TRUE(rejected_with(engine.cancel(OrderId{99}), OrderError::UnknownOrder));
}

TEST_F(CancelTest, CancellingTwiceIsRejectedTheSecondTime) {
    rest(1, Side::Buy, 50, 100);
    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());

    EXPECT_TRUE(rejected_with(engine.cancel(OrderId{1}), OrderError::UnknownOrder));
}

TEST_F(CancelTest, CancelOfAFullyFilledMakerIsRejected) {
    rest(1, Side::Sell, 50, 100);
    submit(2, Side::Buy, 50, 100);

    EXPECT_TRUE(rejected_with(engine.cancel(OrderId{1}), OrderError::UnknownOrder));
}

// A taker that fills completely never rests, so it was never cancellable --
// even though it was accepted a moment earlier.
TEST_F(CancelTest, CancelOfAFullyFilledTakerIsRejected) {
    rest(1, Side::Sell, 50, 100);
    submit(2, Side::Buy, 50, 100);

    EXPECT_TRUE(rejected_with(engine.cancel(OrderId{2}), OrderError::UnknownOrder));
}

TEST_F(CancelTest, ARejectedCancelLeavesTheBookUntouched) {
    rest(1, Side::Buy, 50, 100);
    rest(2, Side::Sell, 51, 100);

    ASSERT_FALSE(engine.cancel(OrderId{99}).has_value());

    EXPECT_EQ(resting_ids(book(), Side::Buy), std::vector{OrderId{1}});
    EXPECT_EQ(resting_ids(book(), Side::Sell), std::vector{OrderId{2}});
    EXPECT_TRUE(book_invariants_hold(book()));
}

// ---------------------------------------------------------------------------
// Accepted
// ---------------------------------------------------------------------------

TEST_F(CancelTest, CancelRemovesTheOrderAndReportsItsQuantity) {
    rest(1, Side::Buy, 50, 100);

    const auto removed = engine.cancel(OrderId{1});

    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, Quantity{100});
    EXPECT_TRUE(book().is_empty(Side::Buy));
    EXPECT_FALSE(book().contains(OrderId{1}));
}

// Spec 8.5 is only checkable because cancel reports what it withdrew.
TEST_F(CancelTest, CancelReportsOnlyTheUnfilledRemainder) {
    rest(1, Side::Sell, 50, 100);
    submit(2, Side::Buy, 50, 40);

    const auto removed = engine.cancel(OrderId{1});

    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, Quantity{60});
}

// The behavioural point: the liquidity is gone, so an order that would have
// crossed it now finds nothing.
TEST_F(CancelTest, ACancelledOrderNoLongerMatches) {
    rest(1, Side::Sell, 50, 100);
    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());

    EXPECT_TRUE(submit(2, Side::Buy, 50, 100).empty());
    EXPECT_EQ(book().best_bid_price(), Price{50});
}

TEST_F(CancelTest, CancelWorksOnEitherSide) {
    rest(1, Side::Buy, 50, 100);
    rest(2, Side::Sell, 51, 100);

    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());
    ASSERT_TRUE(engine.cancel(OrderId{2}).has_value());

    EXPECT_TRUE(book().is_empty(Side::Buy));
    EXPECT_TRUE(book().is_empty(Side::Sell));
}

// Spec 3.2: the id is released when its order leaves the book.
TEST_F(CancelTest, ACancelledIdCanBeSubmittedAgain) {
    rest(1, Side::Buy, 50, 100);
    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());

    rest(1, Side::Sell, 60, 20);

    EXPECT_EQ(book().best_ask_price(), Price{60});
}

// ---------------------------------------------------------------------------
// Queue position (spec 4.2: cancelling disturbs no other order)
// ---------------------------------------------------------------------------

TEST_F(CancelTest, CancellingTheFrontPromotesTheNextArrival) {
    rest(1, Side::Sell, 50, 10);
    rest(2, Side::Sell, 50, 10);
    rest(3, Side::Sell, 50, 10);

    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());

    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{2}, OrderId{3}}));
    EXPECT_EQ(book().best_order(Side::Sell)->id, OrderId{2});
}

TEST_F(CancelTest, CancellingFromTheMiddleClosesTheGap) {
    rest(1, Side::Sell, 50, 10);
    rest(2, Side::Sell, 50, 10);
    rest(3, Side::Sell, 50, 10);

    ASSERT_TRUE(engine.cancel(OrderId{2}).has_value());

    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{1}, OrderId{3}}));
}

TEST_F(CancelTest, CancellingTheLastOrderAtALevelRemovesTheLevel) {
    rest(1, Side::Sell, 50, 10);
    rest(2, Side::Sell, 51, 10);

    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());

    EXPECT_TRUE(book().orders_at(Side::Sell, Price{50}).empty());
    EXPECT_EQ(book().level_prices(Side::Sell), std::vector{Price{51}});
    EXPECT_EQ(book().best_ask_price(), Price{51});
}

TEST_F(CancelTest, CancellingOneLevelLeavesOthersIntact) {
    rest(1, Side::Buy, 50, 10);
    rest(2, Side::Buy, 49, 10);
    rest(3, Side::Buy, 48, 10);

    ASSERT_TRUE(engine.cancel(OrderId{2}).has_value());

    EXPECT_EQ(book().level_prices(Side::Buy), (std::vector{Price{50}, Price{48}}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

} // namespace
