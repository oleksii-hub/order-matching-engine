#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <vector>

// One taker walking several makers and several price levels.
namespace {

using namespace ome;
using namespace ome::test_support;

using SweepTest = EngineTest;

TEST_F(SweepTest, OneTakerConsumesSeveralMakersAtOneLevel) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 50, 10));

    const auto trades = submit(4, Side::Buy, 50, 30).trades();

    ASSERT_EQ(trades.size(), 3u);
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    for (const auto& trade : trades) {
        EXPECT_EQ(trade.taker_order_id, OrderId{4});
        EXPECT_EQ(trade.quantity, Quantity{10});
    }
}

TEST_F(SweepTest, OneTakerWalksSeveralLevelsCheapestFirst) {
    ASSERT_TRUE(rest(1, Side::Sell, 49, 20));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 20));
    ASSERT_TRUE(rest(3, Side::Sell, 51, 20));

    const auto trades = submit(4, Side::Buy, 55, 60).trades();

    ASSERT_EQ(trades.size(), 3u);
    EXPECT_EQ(trades.at(0).price, Price{49});
    EXPECT_EQ(trades.at(1).price, Price{50});
    EXPECT_EQ(trades.at(2).price, Price{51});
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// The remainder rests between the two levels, widening the spread rather than
// jumping it.
TEST_F(SweepTest, ASweepStopsAtTheFirstLevelItCannotCross) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 20));
    ASSERT_TRUE(rest(2, Side::Sell, 52, 20));

    const auto trades = submit(3, Side::Buy, 51, 100).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().price, Price{50});
    EXPECT_EQ(best_bid_price(book()), Price{51});
    EXPECT_EQ(best_ask_price(book()), Price{52});
    EXPECT_EQ(find_resting(book(), OrderId{3})->remaining_quantity(), Quantity{80});
}

TEST_F(SweepTest, ASweepThatExhaustsALevelPromotesTheNextOne) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 20));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 20));

    submit(3, Side::Buy, 50, 20);

    EXPECT_TRUE(orders_at(book(), Side::Sell, Price{50}).empty());
    EXPECT_EQ(best_ask_price(book()), Price{51});
    EXPECT_EQ(level_prices(book(), Side::Sell), std::vector{Price{51}});
}

TEST_F(SweepTest, ASweepEndingMidLevelLeavesThatMakerInPlace) {
    ASSERT_TRUE(rest(1, Side::Sell, 49, 20));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 20));

    const auto trades = submit(3, Side::Buy, 55, 30).trades();

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades.at(1).quantity, Quantity{10});
    EXPECT_EQ(best_ask_price(book()), Price{50});
    EXPECT_EQ(book().best_order(Side::Sell)->remaining_quantity, Quantity{10});
}

// Selling into the bids walks the book downwards, the mirror of a buy sweep.
TEST_F(SweepTest, ASellSweepWalksTheBidsHighestFirst) {
    ASSERT_TRUE(rest(1, Side::Buy, 51, 20));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 20));
    ASSERT_TRUE(rest(3, Side::Buy, 49, 20));

    const auto trades = submit(4, Side::Sell, 45, 60).trades();

    ASSERT_EQ(trades.size(), 3u);
    EXPECT_EQ(trades.at(0).price, Price{51});
    EXPECT_EQ(trades.at(1).price, Price{50});
    EXPECT_EQ(trades.at(2).price, Price{49});
}

TEST_F(SweepTest, ATakerLargerThanTheWholeBookRestsWithWhatIsLeft) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));

    const auto trades = submit(3, Side::Buy, 60, 100).trades();

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_EQ(find_resting(book(), OrderId{3})->remaining_quantity(), Quantity{80});
}

} // namespace
