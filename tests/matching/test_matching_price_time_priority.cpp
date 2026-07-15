#include <gtest/gtest.h>

#include <matching/matching_engine.hpp>
#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>

TEST(MatchingPriceTimePriority, BestBidMatchesFirst) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrderA{OrderId{1}, Side::Bid, Price{49}, Quantity{100}};
    OrderRequest bidOrderB{OrderId{2}, Side::Bid, Price{50}, Quantity{100}};
    OrderRequest askOrder{OrderId{3}, Side::Ask, Price{50}, Quantity{100}};
    auto trades1 = matchingEngine.submit(bidOrderA);
    auto trades2 = matchingEngine.submit(bidOrderB);
    auto trades3 = matchingEngine.submit(askOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{2});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});
}

TEST(MatchingPriceTimePriority, BestAskMatchesFirst) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrderA{OrderId{1}, Side::Ask, Price{51}, Quantity{100}};
    OrderRequest askOrderB{OrderId{2}, Side::Ask, Price{50}, Quantity{100}};
    OrderRequest bidOrder{OrderId{3}, Side::Bid, Price{51}, Quantity{100}};
    auto trades1 = matchingEngine.submit(askOrderA);
    auto trades2 = matchingEngine.submit(askOrderB);
    auto trades3 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{2});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});
}

TEST(MatchingPriceTimePriority, SamePrice_EarlierOrderMatchesFirst) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrderA{OrderId{1}, Side::Bid, Price{50}, Quantity{100}};
    OrderRequest bidOrderB{OrderId{2}, Side::Bid, Price{50}, Quantity{100}};
    OrderRequest bidOrder{OrderId{3}, Side::Ask, Price{50}, Quantity{100}};
    auto trades1 = matchingEngine.submit(bidOrderA);
    auto trades2 = matchingEngine.submit(bidOrderB);
    auto trades3 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});
}

TEST(MatchingPriceTimePriority, SamePrice_AfterFirstExhausted_SecondMatches) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrderA{OrderId{1}, Side::Bid, Price{50}, Quantity{50}};
    OrderRequest bidOrderB{OrderId{2}, Side::Bid, Price{50}, Quantity{50}};
    OrderRequest bidOrder{OrderId{3}, Side::Ask, Price{50}, Quantity{100}};
    auto trades1 = matchingEngine.submit(bidOrderA);
    auto trades2 = matchingEngine.submit(bidOrderB);
    auto trades3 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 2);
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{50});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});

    ASSERT_EQ(trades3->at(1).price_, Price{50});
    ASSERT_EQ(trades3->at(1).quantity_, Quantity{50});
    ASSERT_EQ(trades3->at(1).maker_order_id_, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id_, OrderId{3});

    ASSERT_TRUE(orderBook.is_empty(Side::Bid));
    ASSERT_TRUE(orderBook.is_empty(Side::Ask));
}

TEST(MatchingPriceTimePriority, PriceTimeP_MultipleLevels_PriceBeatsTime) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrderA{OrderId{1}, Side::Bid, Price{49}, Quantity{100}};
    OrderRequest bidOrderB{OrderId{2}, Side::Bid, Price{50}, Quantity{100}};
    OrderRequest bidOrder{OrderId{3}, Side::Ask, Price{49}, Quantity{100}};
    auto trades1 = matchingEngine.submit(bidOrderA);
    auto trades2 = matchingEngine.submit(bidOrderB);
    auto trades3 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 1);
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{100});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{2});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});
}
