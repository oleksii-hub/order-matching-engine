#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using TradeTest = EngineTest;

// The single trade a scenario produced. Fails the test rather than reading past
// the end when a regression produces a different number.
Trade only_trade(const std::vector<Trade>& trades) {
    EXPECT_EQ(trades.size(), 1u) << "expected exactly one trade";
    if (trades.size() == 1) {
        return trades.front();
    }
    return Trade{TradeId{}, OrderId{}, OrderId{}, Side::Buy, Price{0}, Quantity{}};
}

TEST_F(TradeTest, ATradeNamesItsMakerTakerPriceAndQuantity) {
    rest(1, Side::Buy, 50, 100);

    const Trade trade = only_trade(submit(2, Side::Sell, 50, 60));

    EXPECT_EQ(trade.maker_order_id, OrderId{1});
    EXPECT_EQ(trade.taker_order_id, OrderId{2});
    EXPECT_EQ(trade.price, Price{50});
    EXPECT_EQ(trade.quantity, Quantity{60});
}

TEST_F(TradeTest, TheAggressorSideIsTheTakersSide) {
    rest(1, Side::Sell, 50, 10);
    rest(2, Side::Buy, 40, 10);

    EXPECT_EQ(only_trade(submit(3, Side::Buy, 50, 10)).aggressor_side, Side::Buy);
    EXPECT_EQ(only_trade(submit(4, Side::Sell, 40, 10)).aggressor_side, Side::Sell);
}

TEST_F(TradeTest, QuantityIsTheSmallerOfTheTwoSides) {
    rest(1, Side::Buy, 50, 100);

    EXPECT_EQ(only_trade(submit(2, Side::Sell, 50, 60)).quantity, Quantity{60});
    EXPECT_EQ(only_trade(submit(3, Side::Sell, 50, 90)).quantity, Quantity{40});
}

TEST_F(TradeTest, MakerAndTakerAreAlwaysDifferentOrders) {
    rest(1, Side::Sell, 50, 10);
    rest(2, Side::Sell, 50, 10);

    const auto trades = submit(3, Side::Buy, 50, 20);

    ASSERT_EQ(trades.size(), 2u);
    for (const auto& trade : trades) {
        EXPECT_NE(trade.maker_order_id, trade.taker_order_id);
        EXPECT_TRUE(trade.quantity.is_positive());
    }
}

TEST_F(TradeTest, ANonCrossingOrderReportsNoTrades) {
    rest(1, Side::Sell, 51, 10);

    EXPECT_TRUE(submit(2, Side::Buy, 50, 10).empty());
}

// ---------------------------------------------------------------------------
// Execution price: improvement always accrues to the taker (spec 5)
// ---------------------------------------------------------------------------

TEST_F(TradeTest, ABuyingTakerPaysTheMakersLowerAsk) {
    rest(1, Side::Sell, 48, 10);

    // Willing to pay 55, pays 48.
    EXPECT_EQ(only_trade(submit(2, Side::Buy, 55, 10)).price, Price{48});
}

TEST_F(TradeTest, ASellingTakerReceivesTheMakersHigherBid) {
    rest(1, Side::Buy, 55, 10);

    // Would have accepted 48, receives 55.
    EXPECT_EQ(only_trade(submit(2, Side::Sell, 48, 10)).price, Price{55});
}

TEST_F(TradeTest, EqualPricesTradeAtThatPrice) {
    rest(1, Side::Sell, 50, 10);

    EXPECT_EQ(only_trade(submit(2, Side::Buy, 50, 10)).price, Price{50});
}

// Each maker contributes its own price: no blending, and later makers are not
// repriced to the first one.
TEST_F(TradeTest, EachTradeInASweepCarriesItsOwnMakerPrice) {
    rest(1, Side::Sell, 50, 10);
    rest(2, Side::Sell, 52, 10);

    const auto trades = submit(3, Side::Buy, 60, 20);

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades.at(0).price, Price{50});
    EXPECT_EQ(trades.at(1).price, Price{52});
}

// ---------------------------------------------------------------------------
// Trade ids. Not required by spec 3.4, but having chosen to emit one it has to
// be worth something: valid, unique and increasing.
// ---------------------------------------------------------------------------

TEST_F(TradeTest, TradeIdsIncreaseWithinOneSubmit) {
    for (std::uint64_t id = 1; id <= 4; ++id) {
        rest(id, Side::Sell, 50, 10);
    }

    const auto trades = submit(5, Side::Buy, 50, 40);

    ASSERT_EQ(trades.size(), 4u);
    for (std::size_t i = 0; i < trades.size(); ++i) {
        EXPECT_EQ(trades.at(i).trade_id, TradeId{i + 1});
        EXPECT_TRUE(trades.at(i).trade_id.is_valid());
    }
}

TEST_F(TradeTest, TradeIdsContinueAcrossSubmits) {
    rest(1, Side::Sell, 50, 30);

    EXPECT_EQ(only_trade(submit(2, Side::Buy, 50, 10)).trade_id, TradeId{1});
    EXPECT_EQ(only_trade(submit(3, Side::Buy, 50, 10)).trade_id, TradeId{2});
    EXPECT_EQ(only_trade(submit(4, Side::Buy, 50, 10)).trade_id, TradeId{3});
}

} // namespace
