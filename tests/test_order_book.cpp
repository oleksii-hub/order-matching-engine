#include <matching/order/order_request.hpp>
#include <matching/order/order_book.hpp>

#include <gtest/gtest.h>

TEST(TestOrderBook, BidBook_AddSingleOrder_BestPriceIsOrderPrice) {
    OrderRequest buyOrder{OrderId{1}, Side::Bid, Price{50}, Quantity{1}};
    OrderBook orderBook;

    const auto trades = orderBook.submit_order(buyOrder);

    EXPECT_TRUE(trades.has_value());
    EXPECT_TRUE(trades.value().empty());
    auto* bestBid = orderBook.best_bid(Price{50});
    EXPECT_NE(bestBid, nullptr);
    EXPECT_EQ(bestBid->price_, Price{50});
    EXPECT_EQ(bestBid->remaining_quantity_, Quantity{1});
    EXPECT_EQ(bestBid->original_quantity_, Quantity{1});
    EXPECT_EQ(bestBid->side_, Side::Bid);

    auto* bestAsk = orderBook.best_ask(Price{50});
    EXPECT_EQ(bestAsk, nullptr);
}

TEST(TestOrderBook, AskBook_AddSingleOrder_BestPriceIsOrderPrice) {
    OrderRequest sellOrder{OrderId{1}, Side::Ask, Price{50}, Quantity{1}};
    OrderBook orderBook;

    const auto trades = orderBook.submit_order(sellOrder);

    EXPECT_TRUE(trades.has_value());
    EXPECT_TRUE(trades.value().empty());
    auto* bestAsk = orderBook.best_ask(Price{50});
    EXPECT_NE(bestAsk, nullptr);
    EXPECT_EQ(bestAsk->price_, Price{50});
    EXPECT_EQ(bestAsk->remaining_quantity_, Quantity{1});

    auto* bestBid = orderBook.best_bid(Price{50});
    EXPECT_EQ(bestBid, nullptr);
}

TEST(TestOrderBook, BidBook_Empty_BestPriceReturnsNullopt) {
    OrderBook orderBook;
    ASSERT_EQ(nullptr, orderBook.best_bid(Price{50}));
}

TEST(TestOrderBook, AskBook_Empty_BestPriceReturnsNullopt) {
    OrderBook orderBook;
    ASSERT_EQ(nullptr, orderBook.best_ask(Price{50}));
}

TEST(TestOrderBook, BidBook_MultipleOrders_SortedDescending) {
    OrderBook orderBook;

    OrderRequest request1 {OrderId{1}, Side::Bid, Price{50}, Quantity{1}};
    OrderRequest request2 {OrderId{2}, Side::Bid, Price{48}, Quantity{1}};
    OrderRequest request3 {OrderId{3}, Side::Bid, Price{49}, Quantity{1}};

    auto trades1 = orderBook.submit_order(request1);
    auto trades2 = orderBook.submit_order(request2);
    auto trades3 = orderBook.submit_order(request3);

    auto* bestBid = orderBook.best_bid(Price{48});
    EXPECT_NE(bestBid, nullptr);
    EXPECT_EQ(bestBid->id_, OrderId{2});
    EXPECT_EQ(bestBid->price_, Price{48});
}

TEST(TestOrderBook, AskBook_MultipleOrders_SortedAscending) {
    OrderBook orderBook;

    OrderRequest request1 {OrderId{1}, Side::Ask, Price{50}, Quantity{1}};
    OrderRequest request2 {OrderId{2}, Side::Ask, Price{51}, Quantity{1}};
    OrderRequest request3 {OrderId{3}, Side::Ask, Price{52}, Quantity{1}};

    auto trades1 = orderBook.submit_order(request1);
    auto trades2 = orderBook.submit_order(request2);
    auto trades3 = orderBook.submit_order(request3);

    auto* bestAsk = orderBook.best_ask(Price{50});
    EXPECT_NE(bestAsk, nullptr);
    EXPECT_EQ(bestAsk->id_, OrderId{1});
    EXPECT_EQ(bestAsk->price_, Price{50});
}

TEST(TestOrderBook, BidBook_TwoOrdersSamePrice_StoredInFIFOOrder) {
    OrderBook orderBook;

    OrderRequest requestA {OrderId{1}, Side::Bid, Price{50}, Quantity{1}};
    OrderRequest requestB {OrderId{2}, Side::Bid, Price{50}, Quantity{2}};
    OrderRequest requestC {OrderId{4}, Side::Bid, Price{50}, Quantity{3}};
    OrderRequest requestD {OrderId{3}, Side::Bid, Price{50}, Quantity{4}};

    auto trades1 = orderBook.submit_order(requestA);
    auto trades2 = orderBook.submit_order(requestB);
    auto trades3 = orderBook.submit_order(requestC);
    auto trades4 = orderBook.submit_order(requestD);

    auto orders = orderBook.bid_orders_at(Price{50});
    ASSERT_EQ(orders.size(), 4);
    EXPECT_EQ(orders.at(0).id_, OrderId{1});
    EXPECT_EQ(orders.at(1).id_, OrderId{2});
    EXPECT_EQ(orders.at(2).id_, OrderId{4});
    EXPECT_EQ(orders.at(3).id_, OrderId{3});

    auto sellOrders = orderBook.ask_orders_at(Price{50});
    ASSERT_TRUE(sellOrders.empty());
}

TEST(TestOrderBook, AskBook_TwoOrdersSamePrice_StoredInFIFOOrder) {
    OrderBook orderBook;

    OrderRequest requestA {OrderId{1}, Side::Ask, Price{50}, Quantity{1}};
    OrderRequest requestB {OrderId{2}, Side::Ask, Price{50}, Quantity{2}};
    OrderRequest requestC {OrderId{4}, Side::Ask, Price{50}, Quantity{3}};
    OrderRequest requestD {OrderId{3}, Side::Ask, Price{50}, Quantity{4}};

    auto trades1 = orderBook.submit_order(requestA);
    auto trades2 = orderBook.submit_order(requestB);
    auto trades3 = orderBook.submit_order(requestC);
    auto trades4 = orderBook.submit_order(requestD);

    auto orders = orderBook.ask_orders_at(Price{50});
    ASSERT_EQ(orders.size(), 4);
    EXPECT_EQ(orders.at(0).id_, OrderId{1});
    EXPECT_EQ(orders.at(1).id_, OrderId{2});
    EXPECT_EQ(orders.at(2).id_, OrderId{4});
    EXPECT_EQ(orders.at(3).id_, OrderId{3});

    auto bidOrders = orderBook.bid_orders_at(Price{50});
    ASSERT_TRUE(bidOrders.empty());
}

TEST(TestOrderBook, BidBook_AfterAllOrdersRemoved_PriceLevelDoesNotExist) {
    OrderBook orderBook;
}