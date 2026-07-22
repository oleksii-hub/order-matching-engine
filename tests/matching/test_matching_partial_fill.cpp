#include <gtest/gtest.h>

#include <matching/matching_engine.hpp>
#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>

using namespace ome;

TEST(MatchingPartialFillTest, PartialFill_IncomingOrderPartiallyFills_RemainderRests) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrder{OrderId{1}, Side::Sell, Price{50}, Quantity{100}};
    OrderRequest bidOrder{OrderId{2}, Side::Buy, Price{50}, Quantity{60}};
    auto trades1 = matchingEngine.submit(askOrder);
    auto trades2 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{50});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{60});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{2});

    ASSERT_EQ(orderBook.best_ask_price(), Price{50});
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);

    auto* restingOrder = orderBook.front(Side::Sell);
    ASSERT_NE(restingOrder, nullptr);
    ASSERT_EQ(restingOrder->remaining_quantity(), Quantity{40});
    ASSERT_EQ(restingOrder->original_quantity(), Quantity{100});
    ASSERT_EQ(restingOrder->price(), Price{50});
    ASSERT_EQ(restingOrder->side(), Side::Sell);
    ASSERT_FALSE(restingOrder->is_filled());

    ASSERT_TRUE(orderBook.is_empty(Side::Buy));
    ASSERT_FALSE(orderBook.is_empty(Side::Sell));
}

class MatchingRestingOrderPartialFillTest : public ::testing::Test {
protected:
    void SetUp() override {
        const OrderRequest askOrderA{OrderId{1}, Side::Sell, Price{50}, Quantity{100}};
        const OrderRequest askOrderB{OrderId{2}, Side::Sell, Price{50}, Quantity{50}};
        const OrderRequest bidOrder{OrderId{3}, Side::Buy, Price{50}, Quantity{60}};

        const auto trades1 = matchingEngine.submit(askOrderA);
        const auto trades2 = matchingEngine.submit(askOrderB);
        const auto trades3 = matchingEngine.submit(bidOrder);

        ASSERT_TRUE(trades1.has_value());
        ASSERT_TRUE(trades1->empty());
        ASSERT_TRUE(trades2.has_value());
        ASSERT_TRUE(trades2->empty());
        ASSERT_TRUE(trades3.has_value());
        ASSERT_EQ(trades3->size(), 1);

        const auto& trade = trades3->front();
        ASSERT_EQ(trade.price, Price{50});
        ASSERT_EQ(trade.quantity, Quantity{60});
        ASSERT_EQ(trade.maker_order_id, OrderId{1});
        ASSERT_EQ(trade.taker_order_id, OrderId{3});
    }

    OrderBook orderBook;
    MatchingEngine matchingEngine{orderBook};
};

TEST_F(MatchingRestingOrderPartialFillTest, PartialFill_RestingOrderPartiallyFills_KeepsQueuePosition) {
    ASSERT_EQ(orderBook.best_ask_price(), Price{50});
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);

    auto* restingOrder = orderBook.front(Side::Sell);
    ASSERT_NE(restingOrder, nullptr);
    ASSERT_EQ(restingOrder->remaining_quantity(), Quantity{40});
    ASSERT_EQ(restingOrder->original_quantity(), Quantity{100});
    ASSERT_EQ(restingOrder->price(), Price{50});
    ASSERT_EQ(restingOrder->side(), Side::Sell);
    ASSERT_FALSE(restingOrder->is_filled());

    ASSERT_TRUE(orderBook.is_empty(Side::Buy));
    ASSERT_FALSE(orderBook.is_empty(Side::Sell));

    auto askOrders = orderBook.ask_orders_at(Price{50});
    ASSERT_EQ(askOrders.size(), 2);
    ASSERT_EQ(askOrders.at(0).order_id(), OrderId{1});
    ASSERT_EQ(askOrders.at(1).order_id(), OrderId{2});
    ASSERT_EQ(askOrders.at(0).remaining_quantity(), Quantity{40});
    ASSERT_EQ(askOrders.at(1).remaining_quantity(), Quantity{50});
}

TEST_F(MatchingRestingOrderPartialFillTest, PartialFill_RestingOrderPartiallyFills_NextIncomingMatchesFront) {
    const OrderRequest nextBidOrder{OrderId{4}, Side::Buy, Price{50}, Quantity{40}};
    const auto trades = matchingEngine.submit(nextBidOrder);

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);

    const auto& trade = trades->front();
    ASSERT_EQ(trade.price, Price{50});
    ASSERT_EQ(trade.quantity, Quantity{40});
    ASSERT_EQ(trade.maker_order_id, OrderId{1});
    ASSERT_EQ(trade.taker_order_id, OrderId{4});

    const auto askOrders = orderBook.ask_orders_at(Price{50});
    ASSERT_EQ(askOrders.size(), 1);
    ASSERT_EQ(askOrders.at(0).order_id(), OrderId{2});
    ASSERT_EQ(askOrders.at(0).remaining_quantity(), Quantity{50});
}

TEST(MatchingPartialFillTest, PartialFill_IncomingPartiallyFillsMultipleLevels_RemainderRests) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrderA{OrderId{1}, Side::Sell, Price{50}, Quantity{30}};
    OrderRequest askOrderB{OrderId{2}, Side::Sell, Price{51}, Quantity{30}};
    OrderRequest bidOrder{OrderId{3}, Side::Buy, Price{55}, Quantity{100}};
    auto trades1 = matchingEngine.submit(askOrderA);
    auto trades2 = matchingEngine.submit(askOrderB);
    auto trades3 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 2);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{30});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});

    ASSERT_EQ(trades3->at(1).price, Price{51});
    ASSERT_EQ(trades3->at(1).quantity, Quantity{30});
    ASSERT_EQ(trades3->at(1).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id, OrderId{3});

    ASSERT_EQ(orderBook.best_bid_price(), Price{55});
    ASSERT_EQ(orderBook.best_ask_price(), std::nullopt);

    auto* restingOrder = orderBook.front(Side::Buy);
    ASSERT_NE(restingOrder, nullptr);
    ASSERT_EQ(restingOrder->remaining_quantity(), Quantity{40});
    ASSERT_EQ(restingOrder->original_quantity(), Quantity{100});
    ASSERT_EQ(restingOrder->price(), Price{55});
    ASSERT_EQ(restingOrder->side(), Side::Buy);
    ASSERT_FALSE(restingOrder->is_filled());

    ASSERT_TRUE(orderBook.is_empty(Side::Sell));
    ASSERT_FALSE(orderBook.is_empty(Side::Buy));
}

TEST(MatchingPartialFillTest, PartialFill_QuantityAccountingIsExact) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrder{OrderId{1}, Side::Sell, Price{50}, Quantity{73}};
    OrderRequest bidOrder{OrderId{3}, Side::Buy, Price{50}, Quantity{41}};
    auto trades1 = matchingEngine.submit(askOrder);
    auto trades2 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{50});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{41});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{3});

    auto* restingOrder = orderBook.front(Side::Sell);
    ASSERT_NE(restingOrder, nullptr);
    ASSERT_EQ(restingOrder->remaining_quantity(), Quantity{32});
    ASSERT_EQ(restingOrder->original_quantity(), Quantity{73});
    ASSERT_EQ(restingOrder->price(), Price{50});
    ASSERT_EQ(restingOrder->side(), Side::Sell);
    ASSERT_FALSE(restingOrder->is_filled());

    ASSERT_TRUE(orderBook.is_empty(Side::Buy));
    ASSERT_FALSE(orderBook.is_empty(Side::Sell));
}
