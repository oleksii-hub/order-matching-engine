#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

namespace {

using namespace ome;
using namespace ome::test_support;

using FullFillTest = EngineTest;

TEST_F(FullFillTest, BuyerFullyFilledByOneMakerEmptiesTheBook) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    const auto trades = submit(2, Side::Buy, 50, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{1});
    EXPECT_EQ(trades.front().taker_order_id, OrderId{2});
    EXPECT_EQ(trades.front().quantity, Quantity{100});
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

TEST_F(FullFillTest, SellerFullyFilledByOneMakerEmptiesTheBook) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 100));

    const auto trades = submit(2, Side::Sell, 50, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{1});
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// A taker with no remainder must not be inserted, not even briefly.
TEST_F(FullFillTest, AFullyFilledTakerNeverRests) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    submit(2, Side::Buy, 50, 100);

    EXPECT_FALSE(contains(book(), OrderId{2}));
    EXPECT_FALSE(find_resting(book(), OrderId{2}).has_value());
}

TEST_F(FullFillTest, AFullyFilledMakerLeavesTheBook) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 100));

    submit(3, Side::Buy, 50, 100);

    EXPECT_FALSE(contains(book(), OrderId{1}));
    EXPECT_EQ(best_ask_price(book()), Price{51});
}

TEST_F(FullFillTest, ATakerPricedThroughTheBookFillsAtMakerPrices) {
    ASSERT_TRUE(rest(1, Side::Sell, 48, 100));

    const auto trades = submit(2, Side::Buy, 60, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().price, Price{48});
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

} // namespace
