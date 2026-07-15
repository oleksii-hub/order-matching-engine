#include <gtest/gtest.h>

#include <matching/matching_engine.hpp>
#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>

TEST(MatchingFullFillTest, FullFill_ExactMatch_SingleTrade) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrder{OrderId{1}, Side::Bid, Price{50}, Quantity{1}};
    OrderRequest askOrder{OrderId{2}, Side::Ask, Price{50}, Quantity{1}};
    auto trades1 = matchingEngine.submit(bidOrder);
    auto trades2 = matchingEngine.submit(askOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price_, Price{50});
    ASSERT_EQ(trades2->at(0).quantity_, Quantity{1});
    ASSERT_EQ(trades2->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id_, OrderId{2});

    ASSERT_EQ(orderBook.best_ask_price(), std::nullopt);
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);
    ASSERT_EQ(orderBook.front(Side::Ask), nullptr);
    ASSERT_EQ(orderBook.front(Side::Bid), nullptr);

    ASSERT_TRUE(orderBook.is_empty(Side::Bid));
    ASSERT_TRUE(orderBook.is_empty(Side::Ask));
}

TEST(MatchingFullFillTest, FullFill_TakerBuysAtBetterPrice) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrder{OrderId{1}, Side::Ask, Price{49}, Quantity{100}};
    OrderRequest bidOrder{OrderId{2}, Side::Bid, Price{51}, Quantity{100}};
    auto trades1 = matchingEngine.submit(askOrder);
    auto trades2 = matchingEngine.submit(bidOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price_, Price{49});
    ASSERT_EQ(trades2->at(0).quantity_, Quantity{100});
    ASSERT_EQ(trades2->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id_, OrderId{2});

    ASSERT_EQ(orderBook.best_ask_price(), std::nullopt);
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);
    ASSERT_EQ(orderBook.front(Side::Ask), nullptr);
    ASSERT_EQ(orderBook.front(Side::Bid), nullptr);

    ASSERT_TRUE(orderBook.is_empty(Side::Bid));
    ASSERT_TRUE(orderBook.is_empty(Side::Ask));
}

TEST(MatchingFullFillTest, FullFill_TakerSellsAtBetterPrice) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest bidOrder{OrderId{1}, Side::Bid, Price{51}, Quantity{100}};
    OrderRequest askOrder{OrderId{2}, Side::Ask, Price{49}, Quantity{100}};
    auto trades1 = matchingEngine.submit(bidOrder);
    auto trades2 = matchingEngine.submit(askOrder);
    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price_, Price{51});
    ASSERT_EQ(trades2->at(0).quantity_, Quantity{100});
    ASSERT_EQ(trades2->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id_, OrderId{2});

    ASSERT_EQ(orderBook.best_ask_price(), std::nullopt);
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);
    ASSERT_EQ(orderBook.front(Side::Ask), nullptr);
    ASSERT_EQ(orderBook.front(Side::Bid), nullptr);

    ASSERT_TRUE(orderBook.is_empty(Side::Bid));
    ASSERT_TRUE(orderBook.is_empty(Side::Ask));
}

TEST(MatchingFullFillTest, FullFill_IncomingAgainstMultipleOrdersSameLevel) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrderA{OrderId{1}, Side::Ask, Price{50}, Quantity{40}};
    OrderRequest askOrderB{OrderId{2}, Side::Ask, Price{50}, Quantity{60}};
    OrderRequest bidOrder{OrderId{3}, Side::Bid, Price{50}, Quantity{100}};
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
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{40});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});

    ASSERT_EQ(trades3->at(1).price_, Price{50});
    ASSERT_EQ(trades3->at(1).quantity_, Quantity{60});
    ASSERT_EQ(trades3->at(1).maker_order_id_, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id_, OrderId{3});

    ASSERT_EQ(orderBook.best_ask_price(), std::nullopt);
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);
    ASSERT_EQ(orderBook.front(Side::Ask), nullptr);
    ASSERT_EQ(orderBook.front(Side::Bid), nullptr);

    ASSERT_TRUE(orderBook.is_empty(Side::Bid));
    ASSERT_TRUE(orderBook.is_empty(Side::Ask));
}

TEST(MatchingFullFillTest, FullFill_IncomingAgainstMultiplePriceLevels) {
    OrderBook orderBook;
    MatchingEngine matchingEngine(orderBook);

    OrderRequest askOrderA{OrderId{1}, Side::Ask, Price{50}, Quantity{50}};
    OrderRequest askOrderB{OrderId{2}, Side::Ask, Price{51}, Quantity{50}};
    OrderRequest bidOrder{OrderId{3}, Side::Bid, Price{52}, Quantity{100}};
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
    ASSERT_EQ(trades3->at(0).price_, Price{50});
    ASSERT_EQ(trades3->at(0).quantity_, Quantity{50});
    ASSERT_EQ(trades3->at(0).maker_order_id_, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id_, OrderId{3});

    ASSERT_EQ(trades3->at(1).price_, Price{51});
    ASSERT_EQ(trades3->at(1).quantity_, Quantity{50});
    ASSERT_EQ(trades3->at(1).maker_order_id_, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id_, OrderId{3});

    ASSERT_EQ(orderBook.best_ask_price(), std::nullopt);
    ASSERT_EQ(orderBook.best_bid_price(), std::nullopt);
    ASSERT_EQ(orderBook.front(Side::Ask), nullptr);
    ASSERT_EQ(orderBook.front(Side::Bid), nullptr);

    ASSERT_TRUE(orderBook.is_empty(Side::Bid));
    ASSERT_TRUE(orderBook.is_empty(Side::Ask));
}
