#include <gtest/gtest.h>

#include <matching/matching_engine.hpp>
#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>

using namespace ome;

TEST(MatchingNoMatchTest, NoMatch_BuyOrderEmptyBook_RestsInBook) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest buyOrder{OrderId{1}, Side::Buy, Price{50}, Quantity{100}};
    auto trades = matchingEngine.submit(buyOrder);
    ASSERT_TRUE(trades.has_value());
    ASSERT_TRUE(trades.value().empty());
    ASSERT_EQ(orderBook.best_bid_price(), Price{50});
    ASSERT_NE(orderBook.front(Side::Buy), nullptr);
    ASSERT_EQ(orderBook.front(Side::Buy)->remaining_quantity(), Quantity{100});
}

TEST(MatchingNoMatchTest, NoMatch_SellOrderEmptyBook_RestsInBook) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest order{OrderId{1}, Side::Sell, Price{50}, Quantity{100}};
    auto trades = matchingEngine.submit(order);
    ASSERT_TRUE(trades.has_value());
    ASSERT_TRUE(trades.value().empty());
    ASSERT_EQ(orderBook.best_ask_price(), Price{50});
    ASSERT_NE(orderBook.front(Side::Sell), nullptr);
    ASSERT_EQ(orderBook.front(Side::Sell)->remaining_quantity(), Quantity{100});
}

TEST(MatchingNoMatchTest, NoMatch_BidBelowAsk_BothRest) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrder{OrderId{1}, Side::Sell, Price{51}, Quantity{1}};
    OrderRequest bidOrder{OrderId{2}, Side::Buy, Price{50}, Quantity{1}};
    auto trades1 = matchingEngine.submit(askOrder);
    auto trades2 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_EQ(orderBook.best_ask_price(), Price{51});
    ASSERT_EQ(orderBook.best_bid_price(), Price{50});
    ASSERT_NE(orderBook.front(Side::Sell), nullptr);
    ASSERT_EQ(orderBook.front(Side::Sell)->remaining_quantity(), Quantity{1});
    ASSERT_NE(orderBook.front(Side::Buy), nullptr);
    ASSERT_EQ(orderBook.front(Side::Buy)->remaining_quantity(), Quantity{1});
}

TEST(MatchingNoMatchTest, NoMatch_BidEqualsAsk_DoesMatch) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrder{OrderId{1}, Side::Sell, Price{50}, Quantity{1}};
    OrderRequest bidOrder{OrderId{2}, Side::Buy, Price{50}, Quantity{1}};
    auto trades1 = matchingEngine.submit(askOrder);
    auto trades2 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());
}

TEST(MatchingNoMatchTest, NoMatch_MultipleBidsMultipleAsks_NoCross) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrder1{OrderId{1}, Side::Buy, Price{48}, Quantity{1}};
    OrderRequest bidOrder2{OrderId{2}, Side::Buy, Price{49}, Quantity{1}};
    OrderRequest askOrder1{OrderId{1}, Side::Sell, Price{51}, Quantity{1}};
    OrderRequest askOrder2{OrderId{2}, Side::Sell, Price{52}, Quantity{1}};

    auto trades1 = matchingEngine.submit(bidOrder1);
    auto trades2 = matchingEngine.submit(bidOrder2);
    auto trades3 = matchingEngine.submit(askOrder1);
    auto trades4 = matchingEngine.submit(askOrder2);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());
    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());
    ASSERT_TRUE(trades3.has_value());
    ASSERT_TRUE(trades3->empty());
    ASSERT_TRUE(trades4.has_value());
    ASSERT_TRUE(trades4.value().empty());

    ASSERT_EQ(orderBook.bid_orders_at(Price{48}).size(), 1);
    ASSERT_EQ(orderBook.bid_orders_at(Price{49}).size(), 1);
    ASSERT_EQ(orderBook.ask_orders_at(Price{51}).size(), 1);
    ASSERT_EQ(orderBook.ask_orders_at(Price{52}).size(), 1);
}
