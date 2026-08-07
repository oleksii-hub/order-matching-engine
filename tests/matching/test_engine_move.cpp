#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

// The engine is movable but not copyable, like the book it owns. A move must
// carry the whole state: the book, the spent-id set and the trade counter --
// each is checked through behaviour rather than by inspecting internals.
namespace {

using namespace ome;
using namespace ome::test_support;

TEST(EngineMoveTest, TheEngineIsMovableButNotCopyable) {
    static_assert(!std::is_copy_constructible_v<MatchingEngine>);
    static_assert(!std::is_copy_assignable_v<MatchingEngine>);
    static_assert(std::is_nothrow_move_constructible_v<MatchingEngine>);
    SUCCEED();
}

TEST(EngineMoveTest, AMovedEngineKeepsItsBook) {
    MatchingEngine original;
    ASSERT_TRUE(original.submit(OrderRequest{1, Side::Buy, 50, 100}).has_value());
    ASSERT_TRUE(original.submit(OrderRequest{2, Side::Sell, 51, 100}).has_value());

    const MatchingEngine moved = std::move(original);

    EXPECT_EQ(moved.book().best_bid_price(), Price{50});
    EXPECT_EQ(moved.book().best_ask_price(), Price{51});
    EXPECT_EQ(resting_ids(moved.book(), Side::Buy), std::vector{OrderId{1}});
}

// The spent-id set must travel with the engine, or a move would silently
// reopen every id ever accepted.
TEST(EngineMoveTest, AMovedEngineStillRejectsSpentIds) {
    MatchingEngine original;
    ASSERT_TRUE(original.submit(OrderRequest{1, Side::Buy, 50, 10}).has_value());
    ASSERT_TRUE(original.cancel(1).has_value());

    MatchingEngine moved = std::move(original);

    EXPECT_TRUE(
        rejected_with(moved.submit(OrderRequest{1, Side::Buy, 50, 10}), OrderError::DuplicateId));
}

TEST(EngineMoveTest, AMovedEngineContinuesItsTradeIds) {
    MatchingEngine original;
    ASSERT_TRUE(original.submit(OrderRequest{1, Side::Sell, 50, 20}).has_value());

    const auto first = original.submit(OrderRequest{2, Side::Buy, 50, 10});
    ASSERT_TRUE(first.has_value());
    ASSERT_EQ(first->trades.size(), 1u);
    ASSERT_EQ(first->trades.front().trade_id, TradeId{1});

    MatchingEngine moved = std::move(original);

    const auto second = moved.submit(OrderRequest{3, Side::Buy, 50, 10});
    ASSERT_TRUE(second.has_value());
    ASSERT_EQ(second->trades.size(), 1u);
    EXPECT_EQ(second->trades.front().trade_id, TradeId{2});
}

// Cancel reaches an order through the id index, so this only passes if the
// index's iterators survived the move.
TEST(EngineMoveTest, AMovedEngineCanCancelThroughItsIndex) {
    MatchingEngine original;
    ASSERT_TRUE(original.submit(OrderRequest{1, Side::Buy, 50, 10}).has_value());

    MatchingEngine moved = std::move(original);

    EXPECT_EQ(moved.cancel(1), Quantity{10});
    EXPECT_TRUE(moved.book().is_empty(Side::Buy));
}

} // namespace
