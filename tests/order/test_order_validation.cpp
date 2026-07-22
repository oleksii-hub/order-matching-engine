#include <core/order_request.hpp>
#include <book/order_book.hpp>
#include <matching/matching_engine.hpp>
#include <core/trade.hpp>

#include <gtest/gtest.h>

using namespace ome;

TEST(TestOrderValidation, ValidOrder_BuySide_PassesValidation) {
    OrderRequest buyOrder{OrderId{1}, Side::Buy, Price{100}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_TRUE(trades.has_value());
        EXPECT_TRUE(trades.value().empty());
    });
}

TEST(TestOrderValidation, ValidOrder_SellSide_PassesValidation) {
    OrderRequest buyOrder{OrderId{1}, Side::Sell, Price{100}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_TRUE(trades.has_value());
        EXPECT_TRUE(trades.value().empty());
    });
}

TEST(TestOrderValidation, InvalidOrder_ZeroQuantity_IsRejected) {
    OrderRequest buyOrder{OrderId{1}, Side::Sell, Price{100}, Quantity{0}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_FALSE(trades.has_value());
        EXPECT_EQ(trades.error(), OrderError::InvalidQuantity);
    });
}

TEST(TestOrderValidation, InvalidOrder_ZeroPrice_IsRejected) {
    EXPECT_DEATH({ [[maybe_unused]] Price price{0}; }, "OME_ASSERT failed");
}

TEST(TestOrderValidation, InvalidOrder_NegativePrice_IsRejected) {
    EXPECT_DEATH({ [[maybe_unused]] Price price{-5}; }, "OME_ASSERT failed");
}

TEST(TestOrderValidation, InvalidOrder_EmptyId_IsRejected) {
    OrderRequest buyOrder{OrderId{0}, Side::Sell, Price{5}, Quantity{10}};
    OrderBook orderBook;
    MatchingEngine engine(orderBook);

    EXPECT_NO_THROW({
        const auto trades = engine.submit(buyOrder);
        EXPECT_FALSE(trades.has_value());
        EXPECT_EQ(trades.error(), OrderError::InvalidId);
    });
}