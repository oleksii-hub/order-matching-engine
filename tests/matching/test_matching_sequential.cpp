#include <gtest/gtest.h>

#include <cstdint>

#include <matching/matching_engine.hpp>
#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>

using namespace ome;

class MatchingSequential : public ::testing::Test {
protected:
    OrderBook orderBook;
    MatchingEngine matchingEngine{orderBook};
};

TEST_F(MatchingSequential, BuildBookThenMatch) {
    OrderRequest bidOrder1{OrderId{1}, Side::Buy, Price{48}, Quantity{100}};
    OrderRequest bidOrder2{OrderId{2}, Side::Buy, Price{49}, Quantity{100}};
    OrderRequest bidOrder3{OrderId{3}, Side::Buy, Price{50}, Quantity{100}};

    OrderRequest askOrder1{OrderId{4}, Side::Sell, Price{52}, Quantity{100}};
    OrderRequest askOrder2{OrderId{5}, Side::Sell, Price{51}, Quantity{100}};

    auto trades1 = matchingEngine.submit(bidOrder1);
    auto trades2 = matchingEngine.submit(bidOrder2);
    auto trades3 = matchingEngine.submit(bidOrder3);
    auto trades4 = matchingEngine.submit(askOrder1);
    auto trades5 = matchingEngine.submit(askOrder2);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());
    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());
    ASSERT_TRUE(trades3.has_value());
    ASSERT_TRUE(trades3->empty());
    ASSERT_TRUE(trades4.has_value());
    ASSERT_TRUE(trades4->empty());
    ASSERT_TRUE(trades5.has_value());
    ASSERT_TRUE(trades5->empty());

    auto additionalTrade = matchingEngine.submit(OrderRequest{OrderId{6}, Side::Sell, Price{50}, Quantity{100}});

    ASSERT_TRUE(additionalTrade.has_value());
    ASSERT_EQ(additionalTrade->size(), 1);
    ASSERT_EQ(additionalTrade->at(0).price, Price{50});
    ASSERT_EQ(additionalTrade->at(0).quantity, Quantity{100});
    ASSERT_EQ(additionalTrade->at(0).maker_order_id, OrderId{3});
    ASSERT_EQ(additionalTrade->at(0).taker_order_id, OrderId{6});
}

TEST_F(MatchingSequential, Sequential_IncomingOrderSweepsThroughLevels) {
    const auto restingAsk1 = matchingEngine.submit(
        OrderRequest{OrderId{1}, Side::Sell, Price{50}, Quantity{50}});
    const auto restingAsk2 = matchingEngine.submit(
        OrderRequest{OrderId{2}, Side::Sell, Price{51}, Quantity{50}});
    const auto restingAsk3 = matchingEngine.submit(
        OrderRequest{OrderId{3}, Side::Sell, Price{52}, Quantity{50}});

    ASSERT_TRUE(restingAsk1.has_value());
    ASSERT_TRUE(restingAsk1->empty());
    ASSERT_TRUE(restingAsk2.has_value());
    ASSERT_TRUE(restingAsk2->empty());
    ASSERT_TRUE(restingAsk3.has_value());
    ASSERT_TRUE(restingAsk3->empty());

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{4}, Side::Buy, Price{55}, Quantity{200}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 3);

    EXPECT_EQ(trades->at(0).price, Price{50});
    EXPECT_EQ(trades->at(0).quantity, Quantity{50});
    EXPECT_EQ(trades->at(0).maker_order_id, OrderId{1});
    EXPECT_EQ(trades->at(1).price, Price{51});
    EXPECT_EQ(trades->at(1).quantity, Quantity{50});
    EXPECT_EQ(trades->at(1).maker_order_id, OrderId{2});
    EXPECT_EQ(trades->at(2).price, Price{52});
    EXPECT_EQ(trades->at(2).quantity, Quantity{50});
    EXPECT_EQ(trades->at(2).maker_order_id, OrderId{3});

    ASSERT_TRUE(orderBook.is_empty(Side::Sell));
    ASSERT_EQ(orderBook.best_bid_price(), Price{55});

    const auto restingBids = orderBook.bid_orders_at(Price{55});
    ASSERT_EQ(restingBids.size(), 1);
    EXPECT_EQ(restingBids.front().order_id(), OrderId{4});
    EXPECT_EQ(restingBids.front().remaining_quantity(), Quantity{50});
}

TEST_F(MatchingSequential, Sequential_InterleavedBuysAndSells) {
    const auto restingBid = matchingEngine.submit(
        OrderRequest{OrderId{1}, Side::Buy, Price{50}, Quantity{100}});
    const auto restingAsk = matchingEngine.submit(
        OrderRequest{OrderId{2}, Side::Sell, Price{51}, Quantity{100}});

    ASSERT_TRUE(restingBid.has_value());
    ASSERT_TRUE(restingBid->empty());
    ASSERT_TRUE(restingAsk.has_value());
    ASSERT_TRUE(restingAsk->empty());

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{3}, Side::Buy, Price{51}, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().price, Price{51});
    EXPECT_EQ(trades->front().quantity, Quantity{100});
    EXPECT_EQ(trades->front().maker_order_id, OrderId{2});
    EXPECT_EQ(trades->front().taker_order_id, OrderId{3});

    ASSERT_TRUE(orderBook.is_empty(Side::Sell));
    ASSERT_EQ(orderBook.best_bid_price(), Price{50});

    const auto remainingBids = orderBook.bid_orders_at(Price{50});
    ASSERT_EQ(remainingBids.size(), 1);
    EXPECT_EQ(remainingBids.front().order_id(), OrderId{1});
    EXPECT_EQ(remainingBids.front().remaining_quantity(), Quantity{100});
}

TEST_F(MatchingSequential, Sequential_ManyOrdersSameLevel_DrainedSequentially) {
    for (std::uint64_t id = 1; id <= 5; ++id) {
        const auto trades = matchingEngine.submit(
            OrderRequest{OrderId{id}, Side::Sell, Price{50}, Quantity{20}});
        ASSERT_TRUE(trades.has_value());
        ASSERT_TRUE(trades->empty());
    }

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{6}, Side::Buy, Price{50}, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 5);

    for (std::size_t index = 0; index < trades->size(); ++index) {
        EXPECT_EQ(trades->at(index).maker_order_id, OrderId{index + 1});
        EXPECT_EQ(trades->at(index).taker_order_id, OrderId{6});
        EXPECT_EQ(trades->at(index).price, Price{50});
        EXPECT_EQ(trades->at(index).quantity, Quantity{20});
    }

    EXPECT_TRUE(orderBook.is_empty(Side::Sell));
    EXPECT_TRUE(orderBook.is_empty(Side::Buy));
}

TEST_F(MatchingSequential, Sequential_BookDepthAfterMixedActivity) {
    const auto bidAt50 = matchingEngine.submit(
        OrderRequest{OrderId{1}, Side::Buy, Price{50}, Quantity{100}});
    const auto bidAt49 = matchingEngine.submit(
        OrderRequest{OrderId{2}, Side::Buy, Price{49}, Quantity{100}});
    const auto askAt52 = matchingEngine.submit(
        OrderRequest{OrderId{3}, Side::Sell, Price{52}, Quantity{100}});
    const auto askAt51 = matchingEngine.submit(
        OrderRequest{OrderId{4}, Side::Sell, Price{51}, Quantity{50}});

    ASSERT_TRUE(bidAt50.has_value());
    ASSERT_TRUE(bidAt50->empty());
    ASSERT_TRUE(bidAt49.has_value());
    ASSERT_TRUE(bidAt49->empty());
    ASSERT_TRUE(askAt52.has_value());
    ASSERT_TRUE(askAt52->empty());
    ASSERT_TRUE(askAt51.has_value());
    ASSERT_TRUE(askAt51->empty());

    ASSERT_EQ(orderBook.best_bid_price(), Price{50});
    const auto bidsAt50Before = orderBook.bid_orders_at(Price{50});
    const auto bidsAt49Before = orderBook.bid_orders_at(Price{49});
    ASSERT_EQ(bidsAt50Before.size(), 1);
    ASSERT_EQ(bidsAt49Before.size(), 1);
    EXPECT_EQ(bidsAt50Before.front().remaining_quantity(), Quantity{100});
    EXPECT_EQ(bidsAt49Before.front().remaining_quantity(), Quantity{100});

    ASSERT_EQ(orderBook.best_ask_price(), Price{51});
    const auto asksAt51Before = orderBook.ask_orders_at(Price{51});
    const auto asksAt52Before = orderBook.ask_orders_at(Price{52});
    ASSERT_EQ(asksAt51Before.size(), 1);
    ASSERT_EQ(asksAt52Before.size(), 1);
    EXPECT_EQ(asksAt51Before.front().remaining_quantity(), Quantity{50});
    EXPECT_EQ(asksAt52Before.front().remaining_quantity(), Quantity{100});

    const auto trades = matchingEngine.submit(
        OrderRequest{OrderId{5}, Side::Buy, Price{52}, Quantity{150}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 2);
    EXPECT_EQ(trades->at(0).price, Price{51});
    EXPECT_EQ(trades->at(0).quantity, Quantity{50});
    EXPECT_EQ(trades->at(1).price, Price{52});
    EXPECT_EQ(trades->at(1).quantity, Quantity{100});
    EXPECT_TRUE(orderBook.is_empty(Side::Sell));

    ASSERT_EQ(orderBook.best_bid_price(), Price{50});
    const auto bidsAt50After = orderBook.bid_orders_at(Price{50});
    const auto bidsAt49After = orderBook.bid_orders_at(Price{49});
    ASSERT_EQ(bidsAt50After.size(), 1);
    ASSERT_EQ(bidsAt49After.size(), 1);
    EXPECT_EQ(bidsAt50After.front().order_id(), OrderId{1});
    EXPECT_EQ(bidsAt50After.front().remaining_quantity(), Quantity{100});
    EXPECT_EQ(bidsAt49After.front().order_id(), OrderId{2});
    EXPECT_EQ(bidsAt49After.front().remaining_quantity(), Quantity{100});
    EXPECT_TRUE(orderBook.bid_orders_at(Price{52}).empty());
}
