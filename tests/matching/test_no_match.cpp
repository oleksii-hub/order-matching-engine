#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using NoMatchTest = EngineTest;

TEST_F(NoMatchTest, BuyOnAnEmptyBookRests) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));

    EXPECT_EQ(book().best_bid_price(), Price{50});
    EXPECT_TRUE(book().is_empty(Side::Sell));

    const auto front = book().best_order(Side::Buy);
    ASSERT_TRUE(front.has_value());
    EXPECT_EQ(front->id, OrderId{1});
    EXPECT_EQ(front->remaining_quantity, Quantity{100});
}

TEST_F(NoMatchTest, SellOnAnEmptyBookRests) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    EXPECT_EQ(book().best_ask_price(), Price{50});
    EXPECT_TRUE(book().is_empty(Side::Buy));
    EXPECT_EQ(book().best_order(Side::Sell)->remaining_quantity, Quantity{100});
}

TEST_F(NoMatchTest, BidBelowAskLeavesBothResting) {
    ASSERT_TRUE(rest(1, Side::Sell, 51, 1));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 1));

    EXPECT_EQ(book().best_bid_price(), Price{50});
    EXPECT_EQ(book().best_ask_price(), Price{51});
}

// The boundary case: equal prices cross rather than resting side by side.
TEST_F(NoMatchTest, BidEqualToAskCrosses) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 1));

    const auto trades = submit(2, Side::Buy, 50, 1).trades;

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().price, Price{50});
}

TEST_F(NoMatchTest, SeveralLevelsOnEachSideCoexistWhenTheSpreadIsPositive) {
    ASSERT_TRUE(rest(1, Side::Buy, 48, 1));
    ASSERT_TRUE(rest(2, Side::Buy, 49, 1));
    ASSERT_TRUE(rest(3, Side::Sell, 51, 1));
    ASSERT_TRUE(rest(4, Side::Sell, 52, 1));

    EXPECT_EQ(resting_ids(book(), Side::Buy), (std::vector{OrderId{2}, OrderId{1}}));
    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{3}, OrderId{4}}));
}

TEST_F(NoMatchTest, AnOrderNeverMatchesItsOwnSide) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 100));

    EXPECT_EQ(resting_quantity(book(), Side::Buy), 200);
}

} // namespace
