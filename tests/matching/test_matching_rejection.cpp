#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

namespace {

using namespace ome;

class MatchingRejectionTest : public ::testing::Test {
protected:
    OrderBook order_book;
    MatchingEngine matching_engine{order_book};
};

TEST_F(MatchingRejectionTest, ValidOrder_BuySide_IsAccepted) {
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 100, 10});

    ASSERT_TRUE(trades.has_value());
    EXPECT_TRUE(trades->empty());
    EXPECT_EQ(order_book.best_bid_price(), Price{100});
}

TEST_F(MatchingRejectionTest, ValidOrder_SellSide_IsAccepted) {
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 100, 10});

    ASSERT_TRUE(trades.has_value());
    EXPECT_TRUE(trades->empty());
    EXPECT_EQ(order_book.best_ask_price(), Price{100});
}

TEST_F(MatchingRejectionTest, ZeroQuantity_IsRejectedAndBookUnchanged) {
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 100, 0});

    ASSERT_FALSE(trades.has_value());
    EXPECT_EQ(trades.error(), OrderError::InvalidQuantity);
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
}

TEST_F(MatchingRejectionTest, ZeroPrice_IsRejectedAndBookUnchanged) {
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 0, 10});

    ASSERT_FALSE(trades.has_value());
    EXPECT_EQ(trades.error(), OrderError::InvalidPrice);
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
}

TEST_F(MatchingRejectionTest, NegativePrice_IsRejectedAndBookUnchanged) {
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, -5, 10});

    ASSERT_FALSE(trades.has_value());
    EXPECT_EQ(trades.error(), OrderError::InvalidPrice);
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
}

TEST_F(MatchingRejectionTest, InvalidId_IsRejectedAndBookUnchanged) {
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId::invalid(), Side::Sell, 5, 10});

    ASSERT_FALSE(trades.has_value());
    EXPECT_EQ(trades.error(), OrderError::InvalidId);
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
}

TEST_F(MatchingRejectionTest, RejectedOrder_DoesNotDisturbRestingLiquidity) {
    const auto resting_bid =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 100});
    const auto resting_ask =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, 100});
    ASSERT_TRUE(resting_bid.has_value());
    ASSERT_TRUE(resting_ask.has_value());

    // An order that would have crossed, had it been valid.
    const auto rejected =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 51, 0});

    ASSERT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error(), OrderError::InvalidQuantity);

    EXPECT_EQ(order_book.best_bid_price(), Price{50});
    EXPECT_EQ(order_book.best_ask_price(), Price{51});

    const auto bids = order_book.orders_at(Side::Buy, Price{50});
    const auto asks = order_book.orders_at(Side::Sell, Price{51});
    ASSERT_EQ(bids.size(), 1);
    ASSERT_EQ(asks.size(), 1);
    EXPECT_EQ(bids.front().order_id(), OrderId{1});
    EXPECT_EQ(bids.front().remaining_quantity(), Quantity{100});
    EXPECT_EQ(asks.front().order_id(), OrderId{2});
    EXPECT_EQ(asks.front().remaining_quantity(), Quantity{100});
}

TEST_F(MatchingRejectionTest, RejectionDoesNotConsumeATradeId) {
    const auto rejected =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 0});
    ASSERT_FALSE(rejected.has_value());

    const auto resting =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 50, 10});
    ASSERT_TRUE(resting.has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1);
    EXPECT_EQ(trades->front().trade_id, TradeId{1});
}

// ===========================================================================
// Duplicate order id
//
// The rule is scoped to *live* orders: an id is reserved only while its order
// rests, and is released once that order leaves the book -- by fill or by
// cancel. Both halves of that need pinning.
// ===========================================================================

TEST_F(MatchingRejectionTest, DuplicateLiveId_SameSide_IsRejected) {
    const auto first =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10});
    ASSERT_TRUE(first.has_value());

    const auto duplicate =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10});

    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), OrderError::DuplicateId);
}

TEST_F(MatchingRejectionTest, DuplicateLiveId_OppositeSide_IsRejected) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10}).has_value());

    const auto duplicate =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 60, 5});

    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), OrderError::DuplicateId);
}

TEST_F(MatchingRejectionTest, DuplicateLiveId_DifferentPriceAndQuantity_IsRejected) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10}).has_value());

    const auto duplicate =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 40, 999});

    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), OrderError::DuplicateId);
}

TEST_F(MatchingRejectionTest, DuplicateLiveId_PartiallyFilledOrder_IsRejected) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 100}).has_value());
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 40}).has_value());
    ASSERT_EQ(order_book.find(OrderId{1})->remaining_quantity(), Quantity{60});

    const auto duplicate =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10});

    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), OrderError::DuplicateId);
}

// The duplicate must be caught before matching runs, so a rejected order that
// *would* have crossed leaves the resting side exactly as it was.
TEST_F(MatchingRejectionTest, DuplicateId_IsRejectedBeforeMatching) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 100}).has_value());

    const auto duplicate =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 100});

    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), OrderError::DuplicateId);
    EXPECT_EQ(order_book.best_ask_price(), Price{50});
    EXPECT_EQ(order_book.find(OrderId{1})->remaining_quantity(), Quantity{100});
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
}

TEST_F(MatchingRejectionTest, DuplicateId_DoesNotConsumeATradeId) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_FALSE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().trade_id, TradeId{1});
}

TEST_F(MatchingRejectionTest, IdIsReusableOnceTheOrderIsFullyFilled) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10}).has_value());

    const auto reused =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 40, 5});

    ASSERT_TRUE(reused.has_value());
    EXPECT_TRUE(reused->empty());
    EXPECT_EQ(order_book.find(OrderId{1})->side(), Side::Buy);
}

// A taker that filled completely never rested, so its id was never reserved.
TEST_F(MatchingRejectionTest, TakerIdIsReusableWhenItNeverRested) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 10}).has_value());

    const auto reused =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Sell, 60, 5});

    ASSERT_TRUE(reused.has_value());
    EXPECT_EQ(order_book.find(OrderId{2})->price(), Price{60});
}

// Validation runs before the duplicate check, so an invalid *and* duplicate
// request reports the validation failure. Pinning this keeps the error surface
// stable rather than accidental.
TEST_F(MatchingRejectionTest, InvalidAndDuplicate_ReportsTheValidationFailure) {
    ASSERT_TRUE(
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 10}).has_value());

    const auto rejected =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Buy, 50, 0});

    ASSERT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error(), OrderError::InvalidQuantity);
}

} // namespace
