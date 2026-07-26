#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

TEST(MatchingNoMatchTest, NoMatch_BuyOrderEmptyBook_RestsInBook) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest buy_order{
        .id = OrderId{1}, .side = Side::Buy, .price = 50, .quantity = Quantity{100}};
    const auto trades = matching_engine.submit(buy_order);

    ASSERT_TRUE(trades.has_value());
    ASSERT_TRUE(trades.value().empty());
    ASSERT_EQ(order_book.best_bid_price(), Price{50});
    ASSERT_NE(order_book.front(Side::Buy), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy)->remaining_quantity(), Quantity{100});
}

TEST(MatchingNoMatchTest, NoMatch_SellOrderEmptyBook_RestsInBook) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest sell_order{
        .id = OrderId{1}, .side = Side::Sell, .price = 50, .quantity = Quantity{100}};
    const auto trades = matching_engine.submit(sell_order);

    ASSERT_TRUE(trades.has_value());
    ASSERT_TRUE(trades.value().empty());
    ASSERT_EQ(order_book.best_ask_price(), Price{50});
    ASSERT_NE(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Sell)->remaining_quantity(), Quantity{100});
}

TEST(MatchingNoMatchTest, NoMatch_BidBelowAsk_BothRest) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order{
        .id = OrderId{1}, .side = Side::Sell, .price = 51, .quantity = Quantity{1}};
    OrderRequest bid_order{
        .id = OrderId{2}, .side = Side::Buy, .price = 50, .quantity = Quantity{1}};
    const auto trades1 = matching_engine.submit(ask_order);
    const auto trades2 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_EQ(order_book.best_ask_price(), Price{51});
    ASSERT_EQ(order_book.best_bid_price(), Price{50});
    ASSERT_NE(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Sell)->remaining_quantity(), Quantity{1});
    ASSERT_NE(order_book.front(Side::Buy), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy)->remaining_quantity(), Quantity{1});
}

TEST(MatchingNoMatchTest, NoMatch_BidEqualsAsk_DoesMatch) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order{
        .id = OrderId{1}, .side = Side::Sell, .price = 50, .quantity = Quantity{1}};
    OrderRequest bid_order{
        .id = OrderId{2}, .side = Side::Buy, .price = 50, .quantity = Quantity{1}};
    const auto trades1 = matching_engine.submit(ask_order);
    const auto trades2 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());
}

TEST(MatchingNoMatchTest, NoMatch_MultipleBidsMultipleAsks_NoCross) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order1{
        .id = OrderId{1}, .side = Side::Buy, .price = 48, .quantity = Quantity{1}};
    OrderRequest bid_order2{
        .id = OrderId{2}, .side = Side::Buy, .price = 49, .quantity = Quantity{1}};
    OrderRequest ask_order1{
        .id = OrderId{3}, .side = Side::Sell, .price = 51, .quantity = Quantity{1}};
    OrderRequest ask_order2{
        .id = OrderId{4}, .side = Side::Sell, .price = 52, .quantity = Quantity{1}};

    const auto trades1 = matching_engine.submit(bid_order1);
    const auto trades2 = matching_engine.submit(bid_order2);
    const auto trades3 = matching_engine.submit(ask_order1);
    const auto trades4 = matching_engine.submit(ask_order2);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());
    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());
    ASSERT_TRUE(trades3.has_value());
    ASSERT_TRUE(trades3->empty());
    ASSERT_TRUE(trades4.has_value());
    ASSERT_TRUE(trades4->empty());

    ASSERT_EQ(order_book.orders_at(Side::Buy, Price{48}).size(), 1);
    ASSERT_EQ(order_book.orders_at(Side::Buy, Price{49}).size(), 1);
    ASSERT_EQ(order_book.orders_at(Side::Sell, Price{51}).size(), 1);
    ASSERT_EQ(order_book.orders_at(Side::Sell, Price{52}).size(), 1);
}

} // namespace
