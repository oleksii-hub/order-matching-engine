#include <core/order_request.hpp>
#include <book/order_book.hpp>
#include <matching/matching_engine.hpp>
#include <core/trade.hpp>

#include <gtest/gtest.h>

TEST(TestOrderValidation, ValidOrder_BuySide_PassesValidation) {
    OrderRequest buyOrder{OrderId{1}, Side::Bid, Price{100}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_TRUE(trades.has_value());
        EXPECT_TRUE(trades.value().empty());
    });
}

TEST(TestOrderValidation, ValidOrder_SellSide_PassesValidation) {
    OrderRequest buyOrder{OrderId{1}, Side::Ask, Price{100}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_TRUE(trades.has_value());
        EXPECT_TRUE(trades.value().empty());
    });
}

TEST(TestOrderValidation, InvalidOrder_ZeroQuantity_IsRejected) {
    OrderRequest buyOrder{OrderId{1}, Side::Ask, Price{100}, Quantity{0}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_FALSE(trades.has_value());
        EXPECT_EQ(trades.error(), OrderError::invalidQuantity);
    });
}

TEST(TestOrderValidation, InvalidOrder_ZeroPrice_IsRejected) {
    OrderRequest buyOrder{OrderId{1}, Side::Ask, Price{0}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_FALSE(trades.has_value());
        EXPECT_EQ(trades.error(), OrderError::invalidPrice);
    });
}

TEST(TestOrderValidation, InvalidOrder_NegativePrice_IsRejected) {
    OrderRequest buyOrder{OrderId{1}, Side::Ask, Price{-5}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_FALSE(trades.has_value());
        EXPECT_EQ(trades.error(), OrderError::invalidPrice);
    });
}

TEST(TestOrderValidation, InvalidOrder_EmptyId_IsRejected) {
    OrderRequest buyOrder{OrderId{0}, Side::Ask, Price{5}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_FALSE(trades.has_value());
        EXPECT_EQ(trades.error(), OrderError::invalidId);
    });
}