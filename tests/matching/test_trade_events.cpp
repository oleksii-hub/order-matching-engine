#include <gtest/gtest.h>

#include <array>
#include <cstdint>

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
        matching_engine.submit(OrderRequest{maker_id, Side::Buy, 50, 100});
    ASSERT_TRUE(resting_trades.has_value());
    ASSERT_TRUE(resting_trades->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{taker_id, Side::Sell, 50, 100});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().maker_order_id, maker_id);
    EXPECT_EQ(trades->front().taker_order_id, taker_id);
}

TEST_F(TradeEventTest, TradeEvent_PriceIsAlwaysRestingOrdersPrice) {
    const auto resting_trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 49, 100});
    ASSERT_TRUE(resting_trades.has_value());
    ASSERT_TRUE(resting_trades->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 53, 100});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().price, Price{49});
}

TEST_F(TradeEventTest, TradeEvent_QuantityIsMinOfBothSides) {
    const auto resting_trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 100});
    ASSERT_TRUE(resting_trades.has_value());
    ASSERT_TRUE(resting_trades->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 50, 60});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().quantity, Quantity{60});
}

TEST_F(TradeEventTest, TradeEvent_MultipleTradesOrderedCorrectly) {
    constexpr std::array resting_prices{Price{49}, Price{50}, Price{51}};

    for (std::size_t index = 0; index < resting_prices.size(); ++index) {
        const auto resting_trades = matching_engine.submit(OrderRequest{
            OrderId{index + 1}, Side::Sell, resting_prices[index].ticks(), 20});
        ASSERT_TRUE(resting_trades.has_value());
        ASSERT_TRUE(resting_trades->empty());
    }

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Buy, 55, 60});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), resting_prices.size());

    for (std::size_t index = 0; index < trades->size(); ++index) {
        EXPECT_EQ(trades->at(index).maker_order_id, OrderId{index + 1});
        EXPECT_EQ(trades->at(index).taker_order_id, OrderId{4});
        EXPECT_EQ(trades->at(index).price, resting_prices[index]);
        EXPECT_EQ(trades->at(index).quantity, Quantity{20});
    }
}

// ===========================================================================
// Trade ids
//
// A trade id is not strictly required -- but having chosen to emit one, it has
// to be worth something: unique, ordered, and never the reserved sentinel.
// ===========================================================================

TEST_F(TradeEventTest, TradeIdsStartAtTheFirstValidValue) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().trade_id, TradeId{1});
    EXPECT_TRUE(trades->front().trade_id.is_valid());
}

TEST_F(TradeEventTest, TradeIdsAreUniqueAndIncreasingWithinOneSubmit) {
    for (std::uint64_t id = 1; id <= 4; ++id) {
        ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{id}, Side::Sell, 50, 10})
                        .has_value());
    }

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{5}, Side::Buy, 50, 40});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 4u);
    for (std::size_t index = 0; index < trades->size(); ++index) {
        EXPECT_EQ(trades->at(index).trade_id, TradeId{index + 1});
        EXPECT_TRUE(trades->at(index).trade_id.is_valid());
    }
}

TEST_F(TradeEventTest, TradeIdsContinueAcrossSubmits) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 30}).has_value());

    const auto first =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10});
    const auto second =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 10});
    const auto third =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Buy, 50, 10});

    ASSERT_TRUE(first.has_value() && second.has_value() && third.has_value());
    ASSERT_EQ(first->size(), 1u);
    ASSERT_EQ(second->size(), 1u);
    ASSERT_EQ(third->size(), 1u);
    EXPECT_EQ(first->front().trade_id, TradeId{1});
    EXPECT_EQ(second->front().trade_id, TradeId{2});
    EXPECT_EQ(third->front().trade_id, TradeId{3});
}

TEST_F(TradeEventTest, TradeIdsAreScopedToTheEngineNotTheBook) {
    OrderBook other_book;
    MatchingEngine other_engine{other_book};

    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10}).has_value());

    ASSERT_TRUE(
        other_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    const auto trades =
        other_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().trade_id, TradeId{1});
}

// ===========================================================================
// Execution price
//
// Price improvement always accrues to the taker, never to the maker.
// ===========================================================================

TEST_F(TradeEventTest, BuyingTakerGetsTheMakersBetterAskPrice) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 48, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 55, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    // The buyer was willing to pay 55 and paid 48: 7 ticks of improvement.
    EXPECT_EQ(trades->front().price, Price{48});
}

TEST_F(TradeEventTest, SellingTakerGetsTheMakersBetterBidPrice) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 55, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 48, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    // The seller would have accepted 48 and received 55.
    EXPECT_EQ(trades->front().price, Price{55});
}

TEST_F(TradeEventTest, EqualPricesCrossAndTradeAtThatPrice) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().price, Price{50});
}

// Each maker in a sweep contributes its own price -- the taker does not get one
// blended price, and later makers are not repriced to the first one.
TEST_F(TradeEventTest, EachTradeInASweepCarriesItsOwnMakerPrice) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 52, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 60, 20});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 2u);
    EXPECT_EQ(trades->at(0).price, Price{50});
    EXPECT_EQ(trades->at(1).price, Price{52});
    EXPECT_NE(trades->at(0).price, trades->at(1).price);
}

// ===========================================================================
// Trade shape
// ===========================================================================

TEST_F(TradeEventTest, MakerAndTakerAreAlwaysDistinctOrders) {
    for (std::uint64_t id = 1; id <= 3; ++id) {
        ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{id}, Side::Sell, 50, 10})
                        .has_value());
    }

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Buy, 50, 30});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 3u);
    for (const auto& trade : *trades) {
        EXPECT_NE(trade.maker_order_id, trade.taker_order_id);
        EXPECT_TRUE(trade.maker_order_id.is_valid());
        EXPECT_TRUE(trade.taker_order_id.is_valid());
    }
}

TEST_F(TradeEventTest, EveryTradeCarriesAPositiveQuantity) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 7}).has_value());
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, 3}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 55, 100});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 2u);
    for (const auto& trade : *trades) {
        EXPECT_TRUE(trade.quantity.is_positive());
    }
}

TEST_F(TradeEventTest, TakerIsTheIncomingOrderForEveryTradeInASweep) {
    for (std::uint64_t id = 1; id <= 3; ++id) {
        ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{id}, Side::Buy, 50, 10})
                        .has_value());
    }

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Sell, 50, 30});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 3u);
    for (const auto& trade : *trades) {
        EXPECT_EQ(trade.taker_order_id, OrderId{4});
    }
}

TEST_F(TradeEventTest, ANonCrossingOrderProducesNoTradeEvents) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 51, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    EXPECT_TRUE(trades->empty());
}

} // namespace
