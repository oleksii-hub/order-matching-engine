#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>
#include <support/requests.hpp>

#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/submit_result.hpp>
#include <core/trade_id.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using TimeInForceTest = EngineTest;

// --- Immediate-or-cancel ----------------------------------------------------

TEST_F(TimeInForceTest, AnIocThatCrossesNothingIsKilledWholeAndLeavesTheBookUnchanged) {
    ASSERT_TRUE(rest(1, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 49, 10));
    const BookSnapshot before = snapshot();

    const auto ioc = limit(3, Side::Buy, 50, 10, Ioc);
    EXPECT_TRUE(accepted_as(
        engine.submit(ioc), ioc,
        {.outcome = SubmitOutcome::Killed, .killed = 10, .kill_reason = KillReason::TimeInForce}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(3));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(TimeInForceTest, AnIocAgainstAnEmptyBookIsKilledWhole) {
    const auto ioc = limit(1, Side::Sell, 50, 7, Ioc);

    EXPECT_TRUE(accepted_as(
        engine.submit(ioc), ioc,
        {.outcome = SubmitOutcome::Killed, .killed = 7, .kill_reason = KillReason::TimeInForce}));

    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_TRUE(is_spent(1));
}

TEST_F(TimeInForceTest, AnIocThatPartiallyFillsKillsItsRemainderInsteadOfRestingIt) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 30));
    ASSERT_TRUE(rest(2, Side::Sell, 52, 10));

    // At 51 the remainder would have rested had it been GTC.
    const auto ioc = limit(3, Side::Buy, 51, 100, Ioc);
    EXPECT_TRUE(accepted_as(engine.submit(ioc), ioc,
                            {.outcome = SubmitOutcome::Killed,
                             .fills = {{1, 50, 30}},
                             .killed = 70,
                             .kill_reason = KillReason::TimeInForce}));

    EXPECT_FALSE(is_live(3));
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_EQ(queue(Side::Sell, 52), ids({2}));
    EXPECT_EQ(book().live_order_count(), 1);
    EXPECT_TRUE(rejected_with(engine.cancel(3), OrderError::UnknownOrder));
    EXPECT_TRUE(is_spent(3));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// The IOC only decides what happens to its own remainder; the makers it
// reached are consumed exactly as by any other taker, and the rest keep their
// place.
TEST_F(TimeInForceTest, AnIocTreatsMakersExactlyAsOrdinaryMatchingDoes) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 49, 10));

    const auto ioc = limit(4, Side::Sell, 50, 15, Ioc);
    EXPECT_TRUE(
        accepted_as(engine.submit(ioc), ioc,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 50, 5}}}));

    EXPECT_EQ(queue(Side::Buy, 50), ids({2}));
    EXPECT_EQ(remaining_of(2), 5);
    EXPECT_EQ(queue(Side::Buy, 49), ids({3}));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(TimeInForceTest, AnIocThatFullyFillsAnswersExactlyAsAGtcFullFillWould) {
    MatchingEngine gtc_engine;
    for (MatchingEngine* each : {&engine, &gtc_engine}) {
        ASSERT_TRUE(each->submit(limit(1, Side::Sell, 50, 10, Gtc)));
        ASSERT_TRUE(each->submit(limit(2, Side::Sell, 51, 10, Gtc)));
    }

    const auto ioc = limit(3, Side::Buy, 51, 15, Ioc);
    const auto ioc_result = engine.submit(ioc);
    const auto gtc_result = gtc_engine.submit(limit(3, Side::Buy, 51, 15, Gtc));

    EXPECT_TRUE(
        accepted_as(ioc_result, ioc,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 51, 5}}}));
    ASSERT_TRUE(ioc_result.has_value());
    ASSERT_TRUE(gtc_result.has_value());
    EXPECT_EQ(*ioc_result, *gtc_result);
    EXPECT_TRUE(snapshots_match(snapshot(), snapshot_of(gtc_engine.book())));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// --- Fill-or-kill -----------------------------------------------------------

TEST_F(TimeInForceTest, AnFokOneUnitShortIsKilledAndLeavesTheBookBitForBitUnchanged) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 45, 5));
    const BookSnapshot before = snapshot();

    const auto fok = limit(4, Side::Buy, 51, 21, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(fok), fok,
        {.outcome = SubmitOutcome::Killed, .killed = 21, .kill_reason = KillReason::Unfillable}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(4));
    EXPECT_TRUE(rejected_with(engine.cancel(4), OrderError::UnknownOrder));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(TimeInForceTest, AnFokWithExactlyEnoughLiquidityFillsCompletely) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 45, 5));

    const auto fok = limit(4, Side::Buy, 51, 20, Fok);
    EXPECT_TRUE(
        accepted_as(engine.submit(fok), fok,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 51, 10}}}));

    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_EQ(queue(Side::Buy, 45), ids({3}));
    EXPECT_FALSE(is_live(4));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(TimeInForceTest, AnFokSweepsSeveralMakersAndLevelsInPriorityOrder) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 5));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 5));
    ASSERT_TRUE(rest(3, Side::Sell, 51, 5));
    ASSERT_TRUE(rest(4, Side::Sell, 52, 10));

    const auto fok = limit(5, Side::Buy, 52, 18, Fok);
    EXPECT_TRUE(accepted_as(engine.submit(fok), fok,
                            {.outcome = SubmitOutcome::FullyFilled,
                             .fills = {{1, 50, 5}, {2, 50, 5}, {3, 51, 5}, {4, 52, 3}}}));

    EXPECT_EQ(level_prices(book(), Side::Sell), std::vector{Price{52}});
    EXPECT_EQ(remaining_of(4), 7);
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(TimeInForceTest, AnFokSellCountsBidsDownToItsLimitAndNoFurther) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 49, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 48, 10));
    const BookSnapshot before = snapshot();

    const auto too_much = limit(4, Side::Sell, 49, 21, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(too_much), too_much,
        {.outcome = SubmitOutcome::Killed, .killed = 21, .kill_reason = KillReason::Unfillable}));
    EXPECT_TRUE(unchanged_since(before));

    const auto enough = limit(5, Side::Sell, 49, 20, Fok);
    EXPECT_TRUE(
        accepted_as(engine.submit(enough), enough,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 49, 10}}}));
    EXPECT_EQ(queue(Side::Buy, 48), ids({3}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// Enough quantity exists in the book, but not at a price the FOK accepts: the
// scan must stop where matching would stop.
TEST_F(TimeInForceTest, AnFokWhoseLimitStopsTheScanIsKilledThoughLiquidityExistsBeyondIt) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 52, 100));
    const BookSnapshot before = snapshot();

    const auto fok = limit(3, Side::Buy, 51, 20, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(fok), fok,
        {.outcome = SubmitOutcome::Killed, .killed = 20, .kill_reason = KillReason::Unfillable}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(3));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(TimeInForceTest, AnFokAgainstAnEmptyOppositeSideIsKilledAsUnfillable) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    const BookSnapshot before = snapshot();

    const auto fok = limit(2, Side::Buy, 60, 5, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(fok), fok,
        {.outcome = SubmitOutcome::Killed, .killed = 5, .kill_reason = KillReason::Unfillable}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(2));
}

// A refused FOK reports nothing, so it must not advance the trade sequence
// either: the next real trade is still the first.
TEST_F(TimeInForceTest, AnUnfillableFokConsumesNoTradeId) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(engine.submit(limit(2, Side::Buy, 50, 11, Fok)));

    const auto trades = submit(limit(3, Side::Buy, 50, 10, Gtc)).trades();

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades.front().trade_id, TradeId{1});
}

// --- Good-till-cancel -------------------------------------------------------

// The caller-facing default keeps v1 call sites meaning what they meant: an
// omitted time in force on a limit order is GTC, answer for answer.
TEST_F(TimeInForceTest, ALimitOrderWithoutATimeInForceBehavesAsGtc) {
    MatchingEngine explicit_gtc;
    for (MatchingEngine* each : {&engine, &explicit_gtc}) {
        ASSERT_TRUE(each->submit(limit(1, Side::Sell, 50, 10, Gtc)));
    }

    const auto defaulted = engine.submit(OrderRequest{2, Side::Buy, 51, 25});
    const auto gtc = explicit_gtc.submit(limit(2, Side::Buy, 51, 25, Gtc));

    EXPECT_TRUE(accepted_as(
        gtc, limit(2, Side::Buy, 51, 25, Gtc),
        {.outcome = SubmitOutcome::PartiallyFilled, .fills = {{1, 50, 10}}, .resting = 15}));
    ASSERT_TRUE(defaulted.has_value());
    ASSERT_TRUE(gtc.has_value());
    EXPECT_EQ(*defaulted, *gtc);
    EXPECT_TRUE(snapshots_match(snapshot(), snapshot_of(explicit_gtc.book())));
    EXPECT_TRUE(book_invariants_hold(book()));
}

} // namespace
