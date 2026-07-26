#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

TEST(MatchingPartialFillTest, PartialFill_IncomingOrderPartiallyFills_RemainderRests) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order{OrderId{1}, Side::Sell, 50, Quantity{100}};
    OrderRequest bid_order{OrderId{2}, Side::Buy, 50, Quantity{60}};
    const auto trades1 = matching_engine.submit(ask_order);
    const auto trades2 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{50});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{60});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{2});

    ASSERT_EQ(order_book.best_ask_price(), Price{50});
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);

    const auto* resting_order = order_book.front(Side::Sell);
    ASSERT_NE(resting_order, nullptr);
    ASSERT_EQ(resting_order->remaining_quantity(), Quantity{40});
    ASSERT_EQ(resting_order->original_quantity(), Quantity{100});
    ASSERT_EQ(resting_order->price(), Price{50});
    ASSERT_EQ(resting_order->side(), Side::Sell);
    ASSERT_FALSE(resting_order->is_filled());

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_FALSE(order_book.is_empty(Side::Sell));
}

class MatchingRestingOrderPartialFillTest : public ::testing::Test {
protected:
    void SetUp() override {
        const OrderRequest ask_order_a{OrderId{1}, Side::Sell, 50, Quantity{100}};
        const OrderRequest ask_order_b{OrderId{2}, Side::Sell, 50, Quantity{50}};
        const OrderRequest bid_order{OrderId{3}, Side::Buy, 50, Quantity{60}};

        const auto trades1 = matching_engine.submit(ask_order_a);
        const auto trades2 = matching_engine.submit(ask_order_b);
        const auto trades3 = matching_engine.submit(bid_order);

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

    OrderBook order_book;
    MatchingEngine matching_engine{order_book};
};

TEST_F(MatchingRestingOrderPartialFillTest,
       PartialFill_RestingOrderPartiallyFills_KeepsQueuePosition) {
    ASSERT_EQ(order_book.best_ask_price(), Price{50});
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);

    const auto* resting_order = order_book.front(Side::Sell);
    ASSERT_NE(resting_order, nullptr);
    ASSERT_EQ(resting_order->remaining_quantity(), Quantity{40});
    ASSERT_EQ(resting_order->original_quantity(), Quantity{100});
    ASSERT_EQ(resting_order->price(), Price{50});
    ASSERT_EQ(resting_order->side(), Side::Sell);
    ASSERT_FALSE(resting_order->is_filled());

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_FALSE(order_book.is_empty(Side::Sell));

    const auto ask_orders = order_book.orders_at(Side::Sell, Price{50});
    ASSERT_EQ(ask_orders.size(), 2);
    ASSERT_EQ(ask_orders.at(0).order_id(), OrderId{1});
    ASSERT_EQ(ask_orders.at(1).order_id(), OrderId{2});
    ASSERT_EQ(ask_orders.at(0).remaining_quantity(), Quantity{40});
    ASSERT_EQ(ask_orders.at(1).remaining_quantity(), Quantity{50});
}

TEST_F(MatchingRestingOrderPartialFillTest,
       PartialFill_RestingOrderPartiallyFills_NextIncomingMatchesFront) {
    const OrderRequest next_bid_order{OrderId{4}, Side::Buy, 50, Quantity{40}};
    const auto trades = matching_engine.submit(next_bid_order);

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);

    const auto& trade = trades->front();
    ASSERT_EQ(trade.price, Price{50});
    ASSERT_EQ(trade.quantity, Quantity{40});
    ASSERT_EQ(trade.maker_order_id, OrderId{1});
    ASSERT_EQ(trade.taker_order_id, OrderId{4});

    const auto ask_orders = order_book.orders_at(Side::Sell, Price{50});
    ASSERT_EQ(ask_orders.size(), 1);
    ASSERT_EQ(ask_orders.at(0).order_id(), OrderId{2});
    ASSERT_EQ(ask_orders.at(0).remaining_quantity(), Quantity{50});
}

TEST(MatchingPartialFillTest, PartialFill_IncomingPartiallyFillsMultipleLevels_RemainderRests) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order_a{OrderId{1}, Side::Sell, 50, Quantity{30}};
    OrderRequest ask_order_b{OrderId{2}, Side::Sell, 51, Quantity{30}};
    OrderRequest bid_order{OrderId{3}, Side::Buy, 55, Quantity{100}};
    const auto trades1 = matching_engine.submit(ask_order_a);
    const auto trades2 = matching_engine.submit(ask_order_b);
    const auto trades3 = matching_engine.submit(bid_order);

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

    ASSERT_EQ(order_book.best_bid_price(), Price{55});
    ASSERT_EQ(order_book.best_ask_price(), std::nullopt);

    const auto* resting_order = order_book.front(Side::Buy);
    ASSERT_NE(resting_order, nullptr);
    ASSERT_EQ(resting_order->remaining_quantity(), Quantity{40});
    ASSERT_EQ(resting_order->original_quantity(), Quantity{100});
    ASSERT_EQ(resting_order->price(), Price{55});
    ASSERT_EQ(resting_order->side(), Side::Buy);
    ASSERT_FALSE(resting_order->is_filled());

    ASSERT_TRUE(order_book.is_empty(Side::Sell));
    ASSERT_FALSE(order_book.is_empty(Side::Buy));
}

TEST(MatchingPartialFillTest, PartialFill_QuantityAccountingIsExact) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order{OrderId{1}, Side::Sell, 50, Quantity{73}};
    OrderRequest bid_order{OrderId{3}, Side::Buy, 50, Quantity{41}};
    const auto trades1 = matching_engine.submit(ask_order);
    const auto trades2 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{50});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{41});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{3});

    const auto* resting_order = order_book.front(Side::Sell);
    ASSERT_NE(resting_order, nullptr);
    ASSERT_EQ(resting_order->remaining_quantity(), Quantity{32});
    ASSERT_EQ(resting_order->original_quantity(), Quantity{73});
    ASSERT_EQ(resting_order->price(), Price{50});
    ASSERT_EQ(resting_order->side(), Side::Sell);
    ASSERT_FALSE(resting_order->is_filled());

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_FALSE(order_book.is_empty(Side::Sell));
}

} // namespace
