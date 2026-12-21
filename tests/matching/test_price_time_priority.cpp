#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using PriceTimePriorityTest = EngineTest;

TEST_F(PriceTimePriorityTest, TheBestBidMatchesFirst) {
    ASSERT_TRUE(rest(1, Side::Buy, 49, 100));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 100));

    const auto trades = submit(3, Side::Sell, 49, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{2});
    EXPECT_EQ(trades.front().price, Price{50});
}

TEST_F(PriceTimePriorityTest, TheBestAskMatchesFirst) {
    ASSERT_TRUE(rest(1, Side::Sell, 51, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 100));

    const auto trades = submit(3, Side::Buy, 51, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{2});
    EXPECT_EQ(trades.front().price, Price{50});
}

TEST_F(PriceTimePriorityTest, ABetterPriceBeatsAnEarlierArrival) {
    ASSERT_TRUE(rest(1, Side::Buy, 49, 100));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 100));

    const auto trades = submit(3, Side::Sell, 40, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{2});
}

TEST_F(PriceTimePriorityTest, AtOnePriceTheEarlierArrivalMatchesFirst) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 100));

    const auto trades = submit(3, Side::Sell, 50, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{1});
    EXPECT_EQ(resting_ids(book(), Side::Buy), std::vector{OrderId{2}});
}

TEST_F(PriceTimePriorityTest, TheQueueDrainsFrontFirst) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 50));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 50));

    const auto trades = submit(3, Side::Sell, 50, 100).trades();

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades.at(0).maker_order_id, OrderId{1});
    EXPECT_EQ(trades.at(1).maker_order_id, OrderId{2});
    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

// Interleaved so arrival order and price order disagree on both levels.
TEST_F(PriceTimePriorityTest, PriceThenTimeOrdersAWholeSweep) {
    ASSERT_TRUE(rest(1, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(4, Side::Sell, 50, 10));

    const auto trades = submit(5, Side::Buy, 55, 40).trades();

    ASSERT_EQ(trades.size(), 4u);
    EXPECT_EQ(trades.at(0).maker_order_id, OrderId{2});
    EXPECT_EQ(trades.at(1).maker_order_id, OrderId{4});
    EXPECT_EQ(trades.at(2).maker_order_id, OrderId{1});
    EXPECT_EQ(trades.at(3).maker_order_id, OrderId{3});
}

TEST_F(PriceTimePriorityTest, ARepopulatedLevelStartsAFreshQueue) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(engine.cancel(1).has_value());

    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 50, 10));

    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{2}, OrderId{3}}));
}

} // namespace
