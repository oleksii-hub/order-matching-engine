#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

namespace {

using namespace ome;
using namespace ome::test_support;

using PartialFillTest = EngineTest;

// Taker larger than maker: maker fills, taker's remainder rests.
TEST_F(PartialFillTest, TakerRemainderRestsWhenItOutsizesTheMaker) {
    rest(1, Side::Sell, 50, 40);

    const auto trades = submit(2, Side::Buy, 50, 100);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().quantity, Quantity{40});
    EXPECT_TRUE(book().is_empty(Side::Sell));
    EXPECT_EQ(book().best_bid_price(), Price{50});

    const auto remainder = find_resting(book(), OrderId{2});
    ASSERT_TRUE(remainder.has_value());
    EXPECT_EQ(remainder->remaining_quantity(), Quantity{60});
    EXPECT_EQ(remainder->original_quantity(), Quantity{100});
}

// Maker larger than taker: taker fills, maker keeps the remainder.
TEST_F(PartialFillTest, MakerKeepsItsRemainderWhenItOutsizesTheTaker) {
    rest(1, Side::Sell, 50, 100);

    const auto trades = submit(2, Side::Buy, 50, 60);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().quantity, Quantity{60});
    EXPECT_TRUE(book().is_empty(Side::Buy));

    const auto maker = find_resting(book(), OrderId{1});
    ASSERT_TRUE(maker.has_value());
    EXPECT_EQ(maker->remaining_quantity(), Quantity{40});
    EXPECT_EQ(maker->original_quantity(), Quantity{100});
}

// Spec 5: a partial fill must not cost the maker its place. Without this an
// order would be punished for having matched a smaller counter-order.
TEST_F(PartialFillTest, APartiallyFilledMakerKeepsItsQueuePosition) {
    rest(1, Side::Sell, 50, 100);
    rest(2, Side::Sell, 50, 100);
    rest(3, Side::Sell, 50, 100);

    submit(4, Side::Buy, 50, 30);

    EXPECT_EQ(resting_ids(book(), Side::Sell),
              (std::vector{OrderId{1}, OrderId{2}, OrderId{3}}));
    EXPECT_EQ(book().best_order(Side::Sell)->id, OrderId{1});
    EXPECT_EQ(book().best_order(Side::Sell)->remaining_quantity, Quantity{70});
}

TEST_F(PartialFillTest, SuccessivePartialFillsAccumulateThenRetireTheMaker) {
    rest(1, Side::Sell, 50, 100);

    submit(2, Side::Buy, 50, 30);
    EXPECT_EQ(book().best_order(Side::Sell)->remaining_quantity, Quantity{70});

    submit(3, Side::Buy, 50, 70);
    EXPECT_TRUE(book().is_empty(Side::Sell));
    EXPECT_FALSE(book().contains(OrderId{1}));
}

// The taker's remainder rests at its own price, not the maker's.
TEST_F(PartialFillTest, TheRemainderRestsAtTheTakersOwnPrice) {
    rest(1, Side::Sell, 48, 40);

    submit(2, Side::Buy, 55, 100);

    EXPECT_EQ(book().best_bid_price(), Price{55});
    EXPECT_EQ(find_resting(book(), OrderId{2})->price(), Price{55});
}

} // namespace
