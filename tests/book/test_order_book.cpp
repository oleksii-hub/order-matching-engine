#include <book/order_book.hpp>
#include <core/order.hpp>

#include <gtest/gtest.h>

namespace {

using namespace ome;

TEST(TestOrderBook, BidBook_AddSingleOrder_BestPriceIsOrderPrice) {
    Order buy_order{OrderId{1}, Side::Buy, Price{50}, Quantity{1}};
    OrderBook order_book;

    order_book.add_order(buy_order);

    const auto best_bid = order_book.best_bid_price();
    EXPECT_TRUE(best_bid.has_value());
    EXPECT_EQ(best_bid.value(), Price{50});

    const auto best_ask = order_book.best_ask_price();
    EXPECT_FALSE(best_ask.has_value());
}

TEST(TestOrderBook, AskBook_AddSingleOrder_BestPriceIsOrderPrice) {
    Order sell_order{OrderId{1}, Side::Sell, Price{50}, Quantity{1}};
    OrderBook order_book;

    order_book.add_order(sell_order);

    const auto best_ask = order_book.best_ask_price();
    EXPECT_TRUE(best_ask.has_value());
    EXPECT_EQ(best_ask.value(), Price{50});

    const auto best_bid = order_book.best_bid_price();
    EXPECT_FALSE(best_bid.has_value());
}

TEST(TestOrderBook, BidBook_Empty_BestPriceReturnsNullopt) {
    OrderBook order_book;
    ASSERT_FALSE(order_book.best_bid_price().has_value());
}

TEST(TestOrderBook, AskBook_Empty_BestPriceReturnsNullopt) {
    OrderBook order_book;
    ASSERT_FALSE(order_book.best_ask_price().has_value());
}

TEST(TestOrderBook, BidBook_MultipleOrders_SortedDescending) {
    OrderBook order_book;

    Order order1{OrderId{1}, Side::Buy, Price{50}, Quantity{1}};
    Order order2{OrderId{2}, Side::Buy, Price{48}, Quantity{1}};
    Order order3{OrderId{3}, Side::Buy, Price{49}, Quantity{1}};

    order_book.add_order(order1);
    order_book.add_order(order2);
    order_book.add_order(order3);

    const auto best_bid = order_book.best_bid_price();
    EXPECT_TRUE(best_bid.has_value());
    EXPECT_EQ(best_bid.value(), Price{50});
}

TEST(TestOrderBook, AskBook_MultipleOrders_SortedAscending) {
    OrderBook order_book;

    Order order1{OrderId{1}, Side::Sell, Price{50}, Quantity{1}};
    Order order2{OrderId{2}, Side::Sell, Price{51}, Quantity{1}};
    Order order3{OrderId{3}, Side::Sell, Price{52}, Quantity{1}};

    order_book.add_order(order1);
    order_book.add_order(order2);
    order_book.add_order(order3);

    const auto best_ask = order_book.best_ask_price();
    EXPECT_TRUE(best_ask.has_value());
    EXPECT_EQ(best_ask.value(), Price{50});
}

TEST(TestOrderBook, BidBook_TwoOrdersSamePrice_StoredInFIFOOrder) {
    OrderBook order_book;

    Order order_a{OrderId{1}, Side::Buy, Price{50}, Quantity{1}};
    Order order_b{OrderId{2}, Side::Buy, Price{50}, Quantity{2}};
    Order order_c{OrderId{4}, Side::Buy, Price{50}, Quantity{3}};
    Order order_d{OrderId{3}, Side::Buy, Price{50}, Quantity{4}};

    order_book.add_order(order_a);
    order_book.add_order(order_b);
    order_book.add_order(order_c);
    order_book.add_order(order_d);

    const auto orders = order_book.orders_at(Side::Buy, Price{50});
    ASSERT_EQ(orders.size(), 4);
    EXPECT_EQ(orders.at(0).order_id(), OrderId{1});
    EXPECT_EQ(orders.at(1).order_id(), OrderId{2});
    EXPECT_EQ(orders.at(2).order_id(), OrderId{4});
    EXPECT_EQ(orders.at(3).order_id(), OrderId{3});

    const auto sell_orders = order_book.orders_at(Side::Sell, Price{50});
    ASSERT_TRUE(sell_orders.empty());
}

TEST(TestOrderBook, AskBook_TwoOrdersSamePrice_StoredInFIFOOrder) {
    OrderBook order_book;

    Order order_a{OrderId{1}, Side::Sell, Price{50}, Quantity{1}};
    Order order_b{OrderId{2}, Side::Sell, Price{50}, Quantity{2}};
    Order order_c{OrderId{4}, Side::Sell, Price{50}, Quantity{3}};
    Order order_d{OrderId{3}, Side::Sell, Price{50}, Quantity{4}};

    order_book.add_order(order_a);
    order_book.add_order(order_b);
    order_book.add_order(order_c);
    order_book.add_order(order_d);

    const auto orders = order_book.orders_at(Side::Sell, Price{50});
    ASSERT_EQ(orders.size(), 4);
    EXPECT_EQ(orders.at(0).order_id(), OrderId{1});
    EXPECT_EQ(orders.at(1).order_id(), OrderId{2});
    EXPECT_EQ(orders.at(2).order_id(), OrderId{4});
    EXPECT_EQ(orders.at(3).order_id(), OrderId{3});

    const auto bid_orders = order_book.orders_at(Side::Buy, Price{50});
    ASSERT_TRUE(bid_orders.empty());
}

TEST(TestOrderBook, BidBook_MultipleLevels_EachLevelHoldsItsOwnOrders) {
    OrderBook order_book;

    Order order1{OrderId{1}, Side::Buy, Price{50}, Quantity{1}};
    Order order2{OrderId{2}, Side::Buy, Price{50}, Quantity{1}};
    Order order3{OrderId{3}, Side::Buy, Price{50}, Quantity{1}};
    Order order4{OrderId{4}, Side::Buy, Price{49}, Quantity{1}};
    Order order5{OrderId{5}, Side::Buy, Price{49}, Quantity{1}};

    order_book.add_order(order1);
    order_book.add_order(order2);
    order_book.add_order(order3);
    order_book.add_order(order4);
    order_book.add_order(order5);

    const auto orders_at_50 = order_book.orders_at(Side::Buy, Price{50});
    const auto orders_at_49 = order_book.orders_at(Side::Buy, Price{49});

    ASSERT_EQ(orders_at_50.size(), 3);
    ASSERT_EQ(orders_at_49.size(), 2);
}

} // namespace
