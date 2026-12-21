#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

namespace {

using namespace ome;
using namespace ome::test_support;

using PartialFillTest = EngineTest;

TEST_F(PartialFillTest, TakerRemainderRestsWhenItOutsizesTheMaker) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 40));

    const auto trades = submit(2, Side::Buy, 50, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().quantity, Quantity{40});
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_EQ(best_bid_price(book()), Price{50});

    const auto remainder = find_resting(book(), OrderId{2});
    ASSERT_TRUE(remainder.has_value());
    EXPECT_EQ(remainder->remaining_quantity(), Quantity{60});
    EXPECT_EQ(remainder->original_quantity(), Quantity{100});
}

TEST_F(PartialFillTest, MakerKeepsItsRemainderWhenItOutsizesTheTaker) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    const auto trades = submit(2, Side::Buy, 50, 60).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().quantity, Quantity{60});
    EXPECT_TRUE(is_empty(book(), Side::Buy));

    const auto maker = find_resting(book(), OrderId{1});
    ASSERT_TRUE(maker.has_value());
    EXPECT_EQ(maker->remaining_quantity(), Quantity{40});
    EXPECT_EQ(maker->original_quantity(), Quantity{100});
}

// A partial fill must not cost the maker its place, or an order would be
// punished for having matched a smaller counter-order.
TEST_F(PartialFillTest, APartiallyFilledMakerKeepsItsQueuePosition) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 100));
    ASSERT_TRUE(rest(3, Side::Sell, 50, 100));

    submit(4, Side::Buy, 50, 30);

    EXPECT_EQ(resting_ids(book(), Side::Sell), (std::vector{OrderId{1}, OrderId{2}, OrderId{3}}));
    EXPECT_EQ(book().best_order(Side::Sell)->id, OrderId{1});
    EXPECT_EQ(book().best_order(Side::Sell)->remaining_quantity, Quantity{70});
}

TEST_F(PartialFillTest, SuccessivePartialFillsAccumulateThenRetireTheMaker) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    submit(2, Side::Buy, 50, 30);
    EXPECT_EQ(book().best_order(Side::Sell)->remaining_quantity, Quantity{70});

    submit(3, Side::Buy, 50, 70);
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_FALSE(contains(book(), OrderId{1}));
}

TEST_F(PartialFillTest, TheRemainderRestsAtTheTakersOwnPrice) {
    ASSERT_TRUE(rest(1, Side::Sell, 48, 40));

    submit(2, Side::Buy, 55, 100);

    EXPECT_EQ(best_bid_price(book()), Price{55});
    EXPECT_EQ(find_resting(book(), OrderId{2})->price(), Price{55});
}

} // namespace
