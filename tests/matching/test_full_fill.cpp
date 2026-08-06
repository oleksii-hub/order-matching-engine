#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

namespace {

using namespace ome;
using namespace ome::test_support;

using FullFillTest = EngineTest;

TEST_F(FullFillTest, BuyerFullyFilledByOneMakerEmptiesTheBook) {
    rest(1, Side::Sell, 50, 100);

    const auto trades = submit(2, Side::Buy, 50, 100);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{1});
    EXPECT_EQ(trades.front().taker_order_id, OrderId{2});
    EXPECT_EQ(trades.front().quantity, Quantity{100});
    EXPECT_TRUE(book().is_empty(Side::Buy));
    EXPECT_TRUE(book().is_empty(Side::Sell));
}

TEST_F(FullFillTest, SellerFullyFilledByOneMakerEmptiesTheBook) {
    rest(1, Side::Buy, 50, 100);

    const auto trades = submit(2, Side::Sell, 50, 100);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().maker_order_id, OrderId{1});
    EXPECT_TRUE(book().is_empty(Side::Buy));
    EXPECT_TRUE(book().is_empty(Side::Sell));
}

// Spec 4.1: a taker with no remainder must not be inserted, not even briefly.
TEST_F(FullFillTest, AFullyFilledTakerNeverRests) {
    rest(1, Side::Sell, 50, 100);

    submit(2, Side::Buy, 50, 100);

    EXPECT_FALSE(book().contains(OrderId{2}));
    EXPECT_FALSE(find_resting(book(), OrderId{2}).has_value());
}

TEST_F(FullFillTest, AFullyFilledMakerLeavesTheBook) {
    rest(1, Side::Sell, 50, 100);
    rest(2, Side::Sell, 51, 100);

    submit(3, Side::Buy, 50, 100);

    EXPECT_FALSE(book().contains(OrderId{1}));
    EXPECT_EQ(book().best_ask_price(), Price{51});
}

// A taker priced through the book still stops when the liquidity runs out.
TEST_F(FullFillTest, ATakerPricedThroughTheBookFillsAtMakerPrices) {
    rest(1, Side::Sell, 48, 100);

    const auto trades = submit(2, Side::Buy, 60, 100);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().price, Price{48});
    EXPECT_TRUE(book().is_empty(Side::Sell));
}

} // namespace
