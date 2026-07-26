#include <gtest/gtest.h>

#include <cstdint>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

class MatchingSequential : public ::testing::Test {
protected:
    OrderBook order_book;
    MatchingEngine matching_engine{order_book};
};

TEST_F(MatchingSequential, BuildBookThenMatch) {
    OrderRequest bid_order1{OrderId{1}, Side::Buy, 48, Quantity{100}};
    OrderRequest bid_order2{OrderId{2}, Side::Buy, 49, Quantity{100}};
    OrderRequest bid_order3{OrderId{3}, Side::Buy, 50, Quantity{100}};

    OrderRequest ask_order1{OrderId{4}, Side::Sell, 52, Quantity{100}};
    OrderRequest ask_order2{OrderId{5}, Side::Sell, 51, Quantity{100}};

    const auto trades1 = matching_engine.submit(bid_order1);
    const auto trades2 = matching_engine.submit(bid_order2);
    const auto trades3 = matching_engine.submit(bid_order3);
    const auto trades4 = matching_engine.submit(ask_order1);
    const auto trades5 = matching_engine.submit(ask_order2);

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

    const auto additional_trade =
        matching_engine.submit(OrderRequest{OrderId{6}, Side::Sell, 50, Quantity{100}});

    ASSERT_TRUE(additional_trade.has_value());
    ASSERT_EQ(additional_trade->size(), 1);
    ASSERT_EQ(additional_trade->at(0).price, Price{50});
    ASSERT_EQ(additional_trade->at(0).quantity, Quantity{100});
    ASSERT_EQ(additional_trade->at(0).maker_order_id, OrderId{3});
    ASSERT_EQ(additional_trade->at(0).taker_order_id, OrderId{6});
}

TEST_F(MatchingSequential, Sequential_IncomingOrderSweepsThroughLevels) {
    const auto resting_ask1 =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, Quantity{50}});
    const auto resting_ask2 =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, Quantity{50}});
    const auto resting_ask3 =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Sell, 52, Quantity{50}});

    ASSERT_TRUE(resting_ask1.has_value());
    ASSERT_TRUE(resting_ask1->empty());
    ASSERT_TRUE(resting_ask2.has_value());
    ASSERT_TRUE(resting_ask2->empty());
    ASSERT_TRUE(resting_ask3.has_value());
    ASSERT_TRUE(resting_ask3->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Buy, 55, Quantity{200}});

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

    ASSERT_TRUE(order_book.is_empty(Side::Sell));
    ASSERT_EQ(order_book.best_bid_price(), Price{55});

    const auto resting_bids = order_book.orders_at(Side::Buy, Price{55});
    ASSERT_EQ(resting_bids.size(), 1);
    EXPECT_EQ(resting_bids.front().order_id(), OrderId{4});
    EXPECT_EQ(resting_bids.front().remaining_quantity(), Quantity{50});
}

TEST_F(MatchingSequential, Sequential_InterleavedBuysAndSells) {
    const auto resting_bid =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, Quantity{100}});
    const auto resting_ask =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, Quantity{100}});

    ASSERT_TRUE(resting_bid.has_value());
    ASSERT_TRUE(resting_bid->empty());
    ASSERT_TRUE(resting_ask.has_value());
    ASSERT_TRUE(resting_ask->empty());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 51, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().price, Price{51});
    EXPECT_EQ(trades->front().quantity, Quantity{100});
    EXPECT_EQ(trades->front().maker_order_id, OrderId{2});
    EXPECT_EQ(trades->front().taker_order_id, OrderId{3});

    ASSERT_TRUE(order_book.is_empty(Side::Sell));
    ASSERT_EQ(order_book.best_bid_price(), Price{50});

    const auto remaining_bids = order_book.orders_at(Side::Buy, Price{50});
    ASSERT_EQ(remaining_bids.size(), 1);
    EXPECT_EQ(remaining_bids.front().order_id(), OrderId{1});
    EXPECT_EQ(remaining_bids.front().remaining_quantity(), Quantity{100});
}

TEST_F(MatchingSequential, Sequential_ManyOrdersSameLevel_DrainedSequentially) {
    for (std::uint64_t id = 1; id <= 5; ++id) {
        const auto trades =
            matching_engine.submit(OrderRequest{OrderId{id}, Side::Sell, 50, Quantity{20}});
        ASSERT_TRUE(trades.has_value());
        ASSERT_TRUE(trades->empty());
    }

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{6}, Side::Buy, 50, Quantity{100}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 5);

    for (std::size_t index = 0; index < trades->size(); ++index) {
        EXPECT_EQ(trades->at(index).maker_order_id, OrderId{index + 1});
        EXPECT_EQ(trades->at(index).taker_order_id, OrderId{6});
        EXPECT_EQ(trades->at(index).price, Price{50});
        EXPECT_EQ(trades->at(index).quantity, Quantity{20});
    }

    EXPECT_TRUE(order_book.is_empty(Side::Sell));
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
}

TEST_F(MatchingSequential, Sequential_BookDepthAfterMixedActivity) {
    const auto bid_at_50 =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, Quantity{100}});
    const auto bid_at_49 =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 49, Quantity{100}});
    const auto ask_at_52 =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Sell, 52, Quantity{100}});
    const auto ask_at_51 =
        matching_engine.submit(OrderRequest{OrderId{4}, Side::Sell, 51, Quantity{50}});

    ASSERT_TRUE(bid_at_50.has_value());
    ASSERT_TRUE(bid_at_50->empty());
    ASSERT_TRUE(bid_at_49.has_value());
    ASSERT_TRUE(bid_at_49->empty());
    ASSERT_TRUE(ask_at_52.has_value());
    ASSERT_TRUE(ask_at_52->empty());
    ASSERT_TRUE(ask_at_51.has_value());
    ASSERT_TRUE(ask_at_51->empty());

    ASSERT_EQ(order_book.best_bid_price(), Price{50});
    const auto bids_at_50_before = order_book.orders_at(Side::Buy, Price{50});
    const auto bids_at_49_before = order_book.orders_at(Side::Buy, Price{49});
    ASSERT_EQ(bids_at_50_before.size(), 1);
    ASSERT_EQ(bids_at_49_before.size(), 1);
    EXPECT_EQ(bids_at_50_before.front().remaining_quantity(), Quantity{100});
    EXPECT_EQ(bids_at_49_before.front().remaining_quantity(), Quantity{100});

    ASSERT_EQ(order_book.best_ask_price(), Price{51});
    const auto asks_at_51_before = order_book.orders_at(Side::Sell, Price{51});
    const auto asks_at_52_before = order_book.orders_at(Side::Sell, Price{52});
    ASSERT_EQ(asks_at_51_before.size(), 1);
    ASSERT_EQ(asks_at_52_before.size(), 1);
    EXPECT_EQ(asks_at_51_before.front().remaining_quantity(), Quantity{50});
    EXPECT_EQ(asks_at_52_before.front().remaining_quantity(), Quantity{100});

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{5}, Side::Buy, 52, Quantity{150}});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 2);
    EXPECT_EQ(trades->at(0).price, Price{51});
    EXPECT_EQ(trades->at(0).quantity, Quantity{50});
    EXPECT_EQ(trades->at(1).price, Price{52});
    EXPECT_EQ(trades->at(1).quantity, Quantity{100});
    EXPECT_TRUE(order_book.is_empty(Side::Sell));

    ASSERT_EQ(order_book.best_bid_price(), Price{50});
    const auto bids_at_50_after = order_book.orders_at(Side::Buy, Price{50});
    const auto bids_at_49_after = order_book.orders_at(Side::Buy, Price{49});
    ASSERT_EQ(bids_at_50_after.size(), 1);
    ASSERT_EQ(bids_at_49_after.size(), 1);
    EXPECT_EQ(bids_at_50_after.front().order_id(), OrderId{1});
    EXPECT_EQ(bids_at_50_after.front().remaining_quantity(), Quantity{100});
    EXPECT_EQ(bids_at_49_after.front().order_id(), OrderId{2});
    EXPECT_EQ(bids_at_49_after.front().remaining_quantity(), Quantity{100});
    EXPECT_TRUE(order_book.orders_at(Side::Buy, Price{52}).empty());
}

} // namespace
