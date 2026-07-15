#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

class TradeEventTest : public ::testing::Test {
protected:
    OrderBook orderBook;
    MatchingEngine matchingEngine{orderBook};
};

TEST_F(TradeEventTest, TradeEvent_ContainsMakerAndTakerId) {
    constexpr OrderId makerId{1};
    constexpr OrderId takerId{2};

    const auto restingTrades = matchingEngine.submit(
        OrderRequest{makerId, Side::Bid, Price{50}, Quantity{100}});
    ASSERT_TRUE(restingTrades.has_value());
    ASSERT_TRUE(restingTrades->empty());

    const auto trades = matchingEngine.submit(
        OrderRequest{takerId, Side::Ask, Price{50}, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().maker_order_id_, makerId);
    EXPECT_EQ(trades->front().taker_order_id_, takerId);
}

TEST_F(TradeEventTest, TradeEvent_PriceIsAlwaysRestingOrdersPrice) {
    const auto restingTrades = matchingEngine.submit(
        OrderRequest{OrderId{1}, Side::Ask, Price{49}, Quantity{100}});
    ASSERT_TRUE(restingTrades.has_value());
    ASSERT_TRUE(restingTrades->empty());

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{2}, Side::Bid, Price{53}, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().price_, Price{49});
}

TEST_F(TradeEventTest, TradeEvent_QuantityIsMinOfBothSides) {
    const auto restingTrades = matchingEngine.submit(
        OrderRequest{OrderId{1}, Side::Bid, Price{50}, Quantity{100}});
    ASSERT_TRUE(restingTrades.has_value());
    ASSERT_TRUE(restingTrades->empty());

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{2}, Side::Ask, Price{50}, Quantity{60}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().quantity_, Quantity{60});
}

TEST_F(TradeEventTest, TradeEvent_MultipleTradesOrderedCorrectly) {
    constexpr std::array restingPrices{Price{49}, Price{50}, Price{51}};

    for (std::size_t index = 0; index < restingPrices.size(); ++index) {
        const auto restingTrades = matchingEngine.submit(OrderRequest{
            OrderId{index + 1}, Side::Ask, restingPrices[index], Quantity{20}
        });
        ASSERT_TRUE(restingTrades.has_value());
        ASSERT_TRUE(restingTrades->empty());
    }

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{4}, Side::Bid, Price{55}, Quantity{60}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), restingPrices.size());

    for (std::size_t index = 0; index < trades->size(); ++index) {
        EXPECT_EQ(trades->at(index).maker_order_id_, OrderId{index + 1});
        EXPECT_EQ(trades->at(index).taker_order_id_, OrderId{4});
        EXPECT_EQ(trades->at(index).price_, restingPrices[index]);
        EXPECT_EQ(trades->at(index).quantity_, Quantity{20});
    }
}
