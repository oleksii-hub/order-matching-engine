#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

TEST(MatchingFullFillTest, FullFill_ExactMatch_SingleTrade) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order{OrderId{1}, Side::Buy, 50, Quantity{1}};
    OrderRequest ask_order{OrderId{2}, Side::Sell, 50, Quantity{1}};
    const auto trades1 = matching_engine.submit(bid_order);
    const auto trades2 = matching_engine.submit(ask_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{50});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{1});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{2});

    ASSERT_EQ(order_book.best_ask_price(), std::nullopt);
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);
    ASSERT_EQ(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy), nullptr);

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_TRUE(order_book.is_empty(Side::Sell));
}

TEST(MatchingFullFillTest, FullFill_TakerBuysAtBetterPrice) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order{OrderId{1}, Side::Sell, 49, Quantity{100}};
    OrderRequest bid_order{OrderId{2}, Side::Buy, 51, Quantity{100}};
    const auto trades1 = matching_engine.submit(ask_order);
    const auto trades2 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{49});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{100});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{2});

    ASSERT_EQ(order_book.best_ask_price(), std::nullopt);
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);
    ASSERT_EQ(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy), nullptr);

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_TRUE(order_book.is_empty(Side::Sell));
}

TEST(MatchingFullFillTest, FullFill_TakerSellsAtBetterPrice) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest bid_order{OrderId{1}, Side::Buy, 51, Quantity{100}};
    OrderRequest ask_order{OrderId{2}, Side::Sell, 49, Quantity{100}};
    const auto trades1 = matching_engine.submit(bid_order);
    const auto trades2 = matching_engine.submit(ask_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());

    ASSERT_TRUE(trades2.has_value());
    ASSERT_FALSE(trades2->empty());

    ASSERT_EQ(trades2->size(), 1);
    ASSERT_EQ(trades2->at(0).price, Price{51});
    ASSERT_EQ(trades2->at(0).quantity, Quantity{100});
    ASSERT_EQ(trades2->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades2->at(0).taker_order_id, OrderId{2});

    ASSERT_EQ(order_book.best_ask_price(), std::nullopt);
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);
    ASSERT_EQ(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy), nullptr);

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_TRUE(order_book.is_empty(Side::Sell));
}

TEST(MatchingFullFillTest, FullFill_IncomingAgainstMultipleOrdersSameLevel) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order_a{OrderId{1}, Side::Sell, 50, Quantity{40}};
    OrderRequest ask_order_b{OrderId{2}, Side::Sell, 50, Quantity{60}};
    OrderRequest bid_order{OrderId{3}, Side::Buy, 50, Quantity{100}};
    const auto trades1 = matching_engine.submit(ask_order_a);
    const auto trades2 = matching_engine.submit(ask_order_b);
    const auto trades3 = matching_engine.submit(bid_order);

    ASSERT_TRUE(trades1.has_value());
    ASSERT_TRUE(trades1->empty());
    ASSERT_TRUE(trades2.has_value());
    ASSERT_TRUE(trades2->empty());

    ASSERT_TRUE(trades3.has_value());
    ASSERT_FALSE(trades3->empty());

    ASSERT_EQ(trades3->size(), 2);
    ASSERT_EQ(trades3->at(0).price, Price{50});
    ASSERT_EQ(trades3->at(0).quantity, Quantity{40});
    ASSERT_EQ(trades3->at(0).maker_order_id, OrderId{1});
    ASSERT_EQ(trades3->at(0).taker_order_id, OrderId{3});

    ASSERT_EQ(trades3->at(1).price, Price{50});
    ASSERT_EQ(trades3->at(1).quantity, Quantity{60});
    ASSERT_EQ(trades3->at(1).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id, OrderId{3});

    ASSERT_EQ(order_book.best_ask_price(), std::nullopt);
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);
    ASSERT_EQ(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy), nullptr);

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_TRUE(order_book.is_empty(Side::Sell));
}

TEST(MatchingFullFillTest, FullFill_IncomingAgainstMultiplePriceLevels) {
    OrderBook order_book;
    MatchingEngine matching_engine(order_book);

    OrderRequest ask_order_a{OrderId{1}, Side::Sell, 50, Quantity{50}};
    OrderRequest ask_order_b{OrderId{2}, Side::Sell, 51, Quantity{50}};
    OrderRequest bid_order{OrderId{3}, Side::Buy, 52, Quantity{100}};
    const auto trades1 = matching_engine.submit(ask_order_a);
    const auto trades2 = matching_engine.submit(ask_order_b);
    const auto trades3 = matching_engine.submit(bid_order);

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

    ASSERT_EQ(trades3->at(1).price, Price{51});
    ASSERT_EQ(trades3->at(1).quantity, Quantity{50});
    ASSERT_EQ(trades3->at(1).maker_order_id, OrderId{2});
    ASSERT_EQ(trades3->at(1).taker_order_id, OrderId{3});

    ASSERT_EQ(order_book.best_ask_price(), std::nullopt);
    ASSERT_EQ(order_book.best_bid_price(), std::nullopt);
    ASSERT_EQ(order_book.front(Side::Sell), nullptr);
    ASSERT_EQ(order_book.front(Side::Buy), nullptr);

    ASSERT_TRUE(order_book.is_empty(Side::Buy));
    ASSERT_TRUE(order_book.is_empty(Side::Sell));
}

} // namespace
