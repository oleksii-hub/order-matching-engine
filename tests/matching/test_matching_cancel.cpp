#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <support/book_inspector.hpp>

#include <cstdint>
#include <vector>

namespace {

using namespace ome;
using ome::test_support::book_invariants_hold;
using ome::test_support::resting_ids;

class MatchingCancelTest : public ::testing::Test {
protected:
    void rest(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
        const auto trades = matching_engine.submit(OrderRequest{
            OrderId{id}, side, price, quantity});
        ASSERT_TRUE(trades.has_value());
        ASSERT_TRUE(trades->empty()) << "order " << id << " was expected to rest, not trade";
    }

    OrderBook order_book;
    MatchingEngine matching_engine{order_book};
};

// ===========================================================================
// Rejection cases -- a cancel naming no live order is refused
// ===========================================================================

TEST_F(MatchingCancelTest, CancelOnAnEmptyBookIsRejected) {
    const auto result = matching_engine.cancel(OrderId{1});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST_F(MatchingCancelTest, CancelOfANeverSubmittedIdIsRejected) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));

    const auto result = matching_engine.cancel(OrderId{99});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST_F(MatchingCancelTest, CancelOfAnAlreadyCancelledIdIsRejected) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    const auto result = matching_engine.cancel(OrderId{1});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST_F(MatchingCancelTest, CancelOfAFullyFilledMakerIsRejected) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 100));
    ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 100})
                    .has_value());

    const auto result = matching_engine.cancel(OrderId{1});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

// A taker that fills completely never rests, so it is never cancellable -- even
// though it was accepted a moment earlier.
TEST_F(MatchingCancelTest, CancelOfAFullyFilledTakerIsRejected) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 100));
    ASSERT_TRUE(matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 100})
                    .has_value());

    const auto result = matching_engine.cancel(OrderId{2});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST_F(MatchingCancelTest, CancelOfTheInvalidIdIsRejected) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));

    const auto result = matching_engine.cancel(OrderId::invalid());

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST_F(MatchingCancelTest, RejectedCancelLeavesTheBookUntouched) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 51, 100));

    ASSERT_FALSE(matching_engine.cancel(OrderId{99}).has_value());

    EXPECT_EQ(order_book.best_bid_price(), Price{50});
    EXPECT_EQ(order_book.best_ask_price(), Price{51});
    EXPECT_EQ(resting_ids(order_book, Side::Buy), std::vector{OrderId{1}});
    EXPECT_EQ(resting_ids(order_book, Side::Sell), std::vector{OrderId{2}});
    EXPECT_TRUE(book_invariants_hold(order_book));
}

// ===========================================================================
// Successful cancellation
// ===========================================================================

TEST_F(MatchingCancelTest, CancelRemovesTheOrderFromTheBook) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));

    const auto result = matching_engine.cancel(OrderId{1});

    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_FALSE(order_book.best_bid_price().has_value());
    EXPECT_FALSE(order_book.contains(OrderId{1}));
    EXPECT_TRUE(book_invariants_hold(order_book));
}

// The behavioural point of cancelling: the liquidity is gone, so an order that
// would have crossed it now finds nothing.
TEST_F(MatchingCancelTest, CancelledOrderNoLongerMatches) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 100));
    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 100});

    ASSERT_TRUE(trades.has_value());
    EXPECT_TRUE(trades->empty());
    EXPECT_EQ(order_book.best_bid_price(), Price{50});
    EXPECT_TRUE(book_invariants_hold(order_book));
}

TEST_F(MatchingCancelTest, CancelOfAPartiallyFilledOrderRemovesOnlyTheRemainder) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 100));
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{2}, Side::Buy, 50, 40});
    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    ASSERT_EQ(order_book.find(OrderId{1})->remaining_quantity(), Quantity{60});

    const auto result = matching_engine.cancel(OrderId{1});

    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
    // The 40 already executed stays executed -- cancelling withdraws the
    // remainder, it does not unwind a trade.
    EXPECT_EQ(trades->front().quantity, Quantity{40});
}

TEST_F(MatchingCancelTest, CancelWorksOnEitherSide) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 51, 100));

    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_FALSE(order_book.is_empty(Side::Sell));

    ASSERT_TRUE(matching_engine.cancel(OrderId{2}).has_value());
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
    EXPECT_TRUE(book_invariants_hold(order_book));
}

TEST_F(MatchingCancelTest, CancelProducesNoTrades) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 51, 100));

    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    // Nothing crossed while the two orders coexisted, and cancelling cannot
    // create a cross: the book must still be quiet afterwards.
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 10});
    ASSERT_TRUE(trades.has_value());
    EXPECT_TRUE(trades->empty());
}

TEST_F(MatchingCancelTest, CancelDoesNotConsumeATradeId) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 100));
    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 50, 10));
    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().trade_id, TradeId{1});
}

// ===========================================================================
// Queue position is preserved
// ===========================================================================

TEST_F(MatchingCancelTest, CancellingTheFrontPromotesTheNextArrival) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(3, Side::Sell, 50, 10));

    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{9}, Side::Buy, 50, 20});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 2u);
    EXPECT_EQ(trades->at(0).maker_order_id, OrderId{2});
    EXPECT_EQ(trades->at(1).maker_order_id, OrderId{3});
}

TEST_F(MatchingCancelTest, CancellingTheMiddleKeepsTheOthersInArrivalOrder) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(3, Side::Sell, 50, 10));

    ASSERT_TRUE(matching_engine.cancel(OrderId{2}).has_value());

    EXPECT_EQ(resting_ids(order_book, Side::Sell), (std::vector{OrderId{1}, OrderId{3}}));

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{9}, Side::Buy, 50, 20});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 2u);
    EXPECT_EQ(trades->at(0).maker_order_id, OrderId{1});
    EXPECT_EQ(trades->at(1).maker_order_id, OrderId{3});
}

TEST_F(MatchingCancelTest, CancellingTheBackLeavesTheQueueAhead) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(3, Side::Sell, 50, 10));

    ASSERT_TRUE(matching_engine.cancel(OrderId{3}).has_value());

    EXPECT_EQ(resting_ids(order_book, Side::Sell), (std::vector{OrderId{1}, OrderId{2}}));
}

// A cancel must not let a later arrival jump the queue: the survivors keep the
// positions they already held.
TEST_F(MatchingCancelTest, ReAddedOrderJoinsTheBackNotItsOldPosition) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 10));

    EXPECT_EQ(resting_ids(order_book, Side::Sell), (std::vector{OrderId{2}, OrderId{1}}));

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{9}, Side::Buy, 50, 10});
    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().maker_order_id, OrderId{2});
}

// ===========================================================================
// Level and best-price maintenance
// ===========================================================================

TEST_F(MatchingCancelTest, CancellingTheLastOrderAtALevelMovesTheBestPrice) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Buy, 49, 10));
    ASSERT_EQ(order_book.best_bid_price(), Price{50});

    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    EXPECT_EQ(order_book.best_bid_price(), Price{49});
    EXPECT_TRUE(order_book.orders_at(Side::Buy, Price{50}).empty());
    EXPECT_TRUE(book_invariants_hold(order_book));
}

TEST_F(MatchingCancelTest, CancellingOneOfTwoAtALevelKeepsTheLevel) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Buy, 50, 10));

    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    EXPECT_EQ(order_book.best_bid_price(), Price{50});
    EXPECT_EQ(resting_ids(order_book, Side::Buy), std::vector{OrderId{2}});
}

// After cancelling the top of book, the next order must match the level that
// was previously second-best -- not a stale, emptied level.
TEST_F(MatchingCancelTest, MatchingSkipsALevelEmptiedByCancel) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Sell, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Sell, 51, 10));
    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{3}, Side::Buy, 55, 10});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(trades->front().maker_order_id, OrderId{2});
    EXPECT_EQ(trades->front().price, Price{51});
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
}

TEST_F(MatchingCancelTest, CancellingEveryOrderEmptiesTheBook) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Buy, 49, 10));
    ASSERT_NO_FATAL_FAILURE(rest(3, Side::Sell, 51, 10));
    ASSERT_NO_FATAL_FAILURE(rest(4, Side::Sell, 52, 10));

    for (std::uint64_t id = 1; id <= 4; ++id) {
        EXPECT_TRUE(matching_engine.cancel(OrderId{id}).has_value()) << "id " << id;
    }

    EXPECT_TRUE(order_book.is_empty(Side::Buy));
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
    EXPECT_FALSE(order_book.best_bid_price().has_value());
    EXPECT_FALSE(order_book.best_ask_price().has_value());
    EXPECT_TRUE(book_invariants_hold(order_book));
}

// ===========================================================================
// Interaction with duplicate-id rejection
// ===========================================================================

TEST_F(MatchingCancelTest, IdBecomesReusableAfterCancel) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(matching_engine.cancel(OrderId{1}).has_value());

    const auto resubmitted =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 60, 5});

    ASSERT_TRUE(resubmitted.has_value());
    EXPECT_TRUE(resubmitted->empty());
    EXPECT_EQ(order_book.find(OrderId{1})->side(), Side::Sell);
    EXPECT_EQ(order_book.find(OrderId{1})->price(), Price{60});
}

TEST_F(MatchingCancelTest, IdStaysReservedWhileTheOrderIsStillLive) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 10));

    const auto duplicate =
        matching_engine.submit(OrderRequest{OrderId{1}, Side::Sell, 60, 5});

    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), OrderError::DuplicateId);
}

// ===========================================================================
// Longer sequences
// ===========================================================================

TEST_F(MatchingCancelTest, InterleavedSubmitsAndCancelsLeaveAConsistentBook) {
    ASSERT_NO_FATAL_FAILURE(rest(1, Side::Buy, 50, 10));
    ASSERT_NO_FATAL_FAILURE(rest(2, Side::Buy, 50, 20));
    ASSERT_NO_FATAL_FAILURE(rest(3, Side::Buy, 49, 30));
    ASSERT_NO_FATAL_FAILURE(rest(4, Side::Sell, 52, 40));

    ASSERT_TRUE(matching_engine.cancel(OrderId{2}).has_value());
    ASSERT_NO_FATAL_FAILURE(rest(5, Side::Buy, 51, 50));
    ASSERT_TRUE(matching_engine.cancel(OrderId{4}).has_value());
    ASSERT_NO_FATAL_FAILURE(rest(6, Side::Sell, 53, 60));

    EXPECT_EQ(resting_ids(order_book, Side::Buy),
              (std::vector{OrderId{5}, OrderId{1}, OrderId{3}}));
    EXPECT_EQ(resting_ids(order_book, Side::Sell), std::vector{OrderId{6}});
    EXPECT_EQ(order_book.best_bid_price(), Price{51});
    EXPECT_EQ(order_book.best_ask_price(), Price{53});
    EXPECT_TRUE(book_invariants_hold(order_book));
}

TEST_F(MatchingCancelTest, CancelDuringASweepScenarioRemovesExactlyOneMaker) {
    for (std::uint64_t id = 1; id <= 5; ++id) {
        ASSERT_NO_FATAL_FAILURE(rest(id, Side::Sell, 50, 10));
    }

    ASSERT_TRUE(matching_engine.cancel(OrderId{3}).has_value());

    const auto trades =
        matching_engine.submit(OrderRequest{OrderId{9}, Side::Buy, 50, 40});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 4u);
    EXPECT_EQ(trades->at(0).maker_order_id, OrderId{1});
    EXPECT_EQ(trades->at(1).maker_order_id, OrderId{2});
    EXPECT_EQ(trades->at(2).maker_order_id, OrderId{4});
    EXPECT_EQ(trades->at(3).maker_order_id, OrderId{5});
    EXPECT_TRUE(order_book.is_empty(Side::Sell));
    EXPECT_TRUE(order_book.is_empty(Side::Buy));
}

} // namespace
