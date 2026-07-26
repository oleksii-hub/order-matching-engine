#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

TEST(MatchingPriceTimePriority, BestBidMatchesFirst) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order_a{OrderId{1}, Side::Buy, 49, Quantity{100}};
    OrderRequest bid_order_b{OrderId{2}, Side::Buy, 50, Quantity{100}};
    OrderRequest ask_order{OrderId{3}, Side::Sell, 50, Quantity{100}};
    const auto trades1 = matching_engine.submit(bid_order_a);
    const auto trades2 = matching_engine.submit(bid_order_b);
    const auto trades3 = matching_engine.submit(ask_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});
}

TEST(MatchingPriceTimePriority, BestAskMatchesFirst) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order_a{OrderId{1}, Side::Sell, 51, Quantity{100}};
    OrderRequest ask_order_b{OrderId{2}, Side::Sell, 50, Quantity{100}};
    OrderRequest bid_order{OrderId{3}, Side::Buy, 51, Quantity{100}};
    const auto trades1 = matching_engine.submit(ask_order_a);
    const auto trades2 = matching_engine.submit(ask_order_b);
    const auto trades3 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});
}

TEST(MatchingPriceTimePriority, SamePrice_EarlierOrderMatchesFirst) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order_a{OrderId{1}, Side::Buy, 50, Quantity{100}};
    OrderRequest bid_order_b{OrderId{2}, Side::Buy, 50, Quantity{100}};
    OrderRequest ask_order{OrderId{3}, Side::Sell, 50, Quantity{100}};
    const auto trades1 = matching_engine.submit(bid_order_a);
    const auto trades2 = matching_engine.submit(bid_order_b);
    const auto trades3 = matching_engine.submit(ask_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});
}

TEST(MatchingPriceTimePriority, SamePrice_AfterFirstExhausted_SecondMatches) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order_a{OrderId{1}, Side::Buy, 50, Quantity{50}};
    OrderRequest bid_order_b{OrderId{2}, Side::Buy, 50, Quantity{50}};
    OrderRequest ask_order{OrderId{3}, Side::Sell, 50, Quantity{100}};
    const auto trades1 = matching_engine.submit(bid_order_a);
    const auto trades2 = matching_engine.submit(bid_order_b);
    const auto trades3 = matching_engine.submit(ask_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 2);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{50});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});

    ASSERT_EQ(trades3->at(1).price, Price{50});
    ASSERT_EQ(trades3->at(1).quantity, Quantity{50});
    ASSERT_EQ(trades3->at(1).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id, OrderId{3});

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_TRUE(order_book.is_empty(Side::Sell));
}

TEST(MatchingPriceTimePriority, PriceTimeP_MultipleLevels_PriceBeatsTime) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order_a{OrderId{1}, Side::Buy, 49, Quantity{100}};
    OrderRequest bid_order_b{OrderId{2}, Side::Buy, 50, Quantity{100}};
    OrderRequest ask_order{OrderId{3}, Side::Sell, 49, Quantity{100}};
    const auto trades1 = matching_engine.submit(bid_order_a);
    const auto trades2 = matching_engine.submit(bid_order_b);
    const auto trades3 = matching_engine.submit(ask_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});
}

} // namespace
