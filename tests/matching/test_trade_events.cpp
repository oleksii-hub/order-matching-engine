#include <gtest/gtest.h>

#include <array>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

class TradeEventTest : public ::testing::Test {
protected:
    OrderBook order_book;
    MatchingEngine matching_engine{order_book};
};

TEST_F(TradeEventTest, TradeEvent_ContainsMakerAndTakerId) {
    constexpr OrderId maker_id{1};
    constexpr OrderId taker_id{2};

    const auto resting_trades =
        matching_engine.submit(OrderRequest{maker_id, Side::Buy, 50, Quantity{100}});
    ASSERT_TRUE(resting_trades.has_value());
    ASSERT_TRUE(resting_trades->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{taker_id, Side::Sell, 50, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().maker_order_id, maker_id);
    EXPECT_EQ(trades->front().taker_order_id, taker_id);
}

TEST_F(TradeEventTest, TradeEvent_PriceIsAlwaysRestingOrdersPrice) {
    const auto resting_trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 49, Quantity{100}});
    ASSERT_TRUE(resting_trades.has_value());
    ASSERT_TRUE(resting_trades->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 53, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().price, Price{49});
}

TEST_F(TradeEventTest, TradeEvent_QuantityIsMinOfBothSides) {
    const auto resting_trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, Quantity{100}});
    ASSERT_TRUE(resting_trades.has_value());
    ASSERT_TRUE(resting_trades->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 50, Quantity{60}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().quantity, Quantity{60});
}

TEST_F(TradeEventTest, TradeEvent_MultipleTradesOrderedCorrectly) {
    constexpr std::array resting_prices{Price{49}, Price{50}, Price{51}};

    for (std::size_t index = 0; index < resting_prices.size(); ++index) {
        const auto resting_trades = matching_engine.submit(OrderRequest{
            OrderId{index + 1}, Side::Sell, resting_prices[index].ticks(), Quantity{20}});
        ASSERT_TRUE(resting_trades.has_value());
        ASSERT_TRUE(resting_trades->empty());
    }

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Buy, 55, Quantity{60}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), resting_prices.size());

    for (std::size_t index = 0; index < trades->size(); ++index) {
        EXPECT_EQ(trades->at(index).maker_order_id, OrderId{index + 1});
        EXPECT_EQ(trades->at(index).taker_order_id, OrderId{4});
        EXPECT_EQ(trades->at(index).price, resting_prices[index]);
        EXPECT_EQ(trades->at(index).quantity, Quantity{20});
    }
}

} // namespace
