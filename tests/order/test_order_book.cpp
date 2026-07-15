#include <core/order.hpp>
#include <book/order_book.hpp>

#include <gtest/gtest.h>

TEST(TestOrderBook, BidBook_AddSingleOrder_BestPriceIsOrderPrice) {
    Order buyOrder{OrderId{1}, Side::Bid, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    OrderBook orderBook;

    orderBook.add_order(buyOrder);

    const auto bestBid = orderBook.best_bid_price();
    EXPECT_TRUE(bestBid.has_value());
    EXPECT_EQ(bestBid.value(), Price{50});

    const auto bestAsk = orderBook.best_ask_price();
    EXPECT_FALSE(bestAsk.has_value());
}

TEST(TestOrderBook, AskBook_AddSingleOrder_BestPriceIsOrderPrice) {
    Order buyOrder{OrderId{1}, Side::Ask, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    OrderBook orderBook;

    orderBook.add_order(buyOrder);

    auto bestAsk = orderBook.best_ask_price();
    EXPECT_TRUE(bestAsk.has_value());
    EXPECT_EQ(bestAsk.value(), Price{50});

    auto bestBid = orderBook.best_bid_price();
    EXPECT_FALSE(bestBid.has_value());
}

TEST(TestOrderBook, BidBook_Empty_BestPriceReturnsNullopt) {
    OrderBook orderBook;
    ASSERT_FALSE(orderBook.best_bid_price().has_value());
}

TEST(TestOrderBook, AskBook_Empty_BestPriceReturnsNullopt) {
    OrderBook orderBook;
    ASSERT_FALSE(orderBook.best_ask_price().has_value());
}

TEST(TestOrderBook, BidBook_MultipleOrders_SortedDescending) {
    OrderBook orderBook;

    Order order1 {OrderId{1}, Side::Bid, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    Order order2 {OrderId{2}, Side::Bid, Price{48}, Quantity{1}, Quantity{1}, SequenceNumber{2}};
    Order order3 {OrderId{3}, Side::Bid, Price{49}, Quantity{1}, Quantity{1}, SequenceNumber{3}};

    orderBook.add_order(order1);
    orderBook.add_order(order2);
    orderBook.add_order(order3);

    auto bestBid = orderBook.best_bid_price();
    EXPECT_TRUE(bestBid.has_value());
    EXPECT_EQ(bestBid.value(), Price{50});
}

TEST(TestOrderBook, AskBook_MultipleOrders_SortedAscending) {
    OrderBook orderBook;

    Order order1 {OrderId{1}, Side::Ask, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    Order order2 {OrderId{2}, Side::Ask, Price{51}, Quantity{1}, Quantity{1}, SequenceNumber{2}};
    Order order3 {OrderId{3}, Side::Ask, Price{52}, Quantity{1}, Quantity{1}, SequenceNumber{3}};

    orderBook.add_order(order1);
    orderBook.add_order(order2);
    orderBook.add_order(order3);

    auto bestAsk = orderBook.best_ask_price();
    EXPECT_TRUE(bestAsk.has_value());
    EXPECT_EQ(bestAsk.value(), Price{50});
}

TEST(TestOrderBook, BidBook_TwoOrdersSamePrice_StoredInFIFOOrder) {
    OrderBook orderBook;

    Order requestA {OrderId{1}, Side::Bid, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    Order requestB {OrderId{2}, Side::Bid, Price{50}, Quantity{2}, Quantity{2}, SequenceNumber{2}};
    Order requestC {OrderId{4}, Side::Bid, Price{50}, Quantity{3}, Quantity{3}, SequenceNumber{3}};
    Order requestD {OrderId{3}, Side::Bid, Price{50}, Quantity{4}, Quantity{4}, SequenceNumber{4}};

    orderBook.add_order(requestA);
    orderBook.add_order(requestB);
    orderBook.add_order(requestC);
    orderBook.add_order(requestD);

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

    Order requestA {OrderId{1}, Side::Ask, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    Order requestB {OrderId{2}, Side::Ask, Price{50}, Quantity{2}, Quantity{2}, SequenceNumber{2}};
    Order requestC {OrderId{4}, Side::Ask, Price{50}, Quantity{3}, Quantity{3}, SequenceNumber{3}};
    Order requestD {OrderId{3}, Side::Ask, Price{50}, Quantity{4}, Quantity{4}, SequenceNumber{4}};

    orderBook.add_order(requestA);
    orderBook.add_order(requestB);
    orderBook.add_order(requestC);
    orderBook.add_order(requestD);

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

    Order order1 {OrderId{1}, Side::Bid, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{1}};
    Order order2 {OrderId{2}, Side::Bid, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{2}};
    Order order3 {OrderId{3}, Side::Bid, Price{50}, Quantity{1}, Quantity{1}, SequenceNumber{3}};
    Order order4 {OrderId{3}, Side::Bid, Price{49}, Quantity{1}, Quantity{1}, SequenceNumber{3}};
    Order order5 {OrderId{3}, Side::Bid, Price{49}, Quantity{1}, Quantity{1}, SequenceNumber{3}};

    orderBook.add_order(order1);
    orderBook.add_order(order2);
    orderBook.add_order(order3);
    orderBook.add_order(order4);
    orderBook.add_order(order5);

    auto ordersAt50 = orderBook.bid_orders_at(Price{50});
    auto ordersAt49 = orderBook.bid_orders_at(Price{49});

    ASSERT_EQ(ordersAt50.size(), 3);
    ASSERT_EQ(ordersAt49.size(), 2);
}