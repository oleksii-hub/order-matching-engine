#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>
#include <support/requests.hpp>

#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/order_limits.hpp>
#include <api/submit_result.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

using MarketOrderTest = EngineTest;

// --- Sweeping ---------------------------------------------------------------

TEST_F(MarketOrderTest, AMarketBuySweepsLevelsTradingAtEachMakersPrice) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 53, 10));

    const auto order = market(4, Side::Buy, 25, Ioc);
    EXPECT_TRUE(accepted_as(
        engine.submit(order), order,
        {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 51, 10}, {3, 53, 5}}}));

    EXPECT_EQ(level_prices(book(), Side::Sell), std::vector{Price{53}});
    EXPECT_EQ(remaining_of(3), 5);
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(MarketOrderTest, AMarketSellSweepsBidsFromTheHighestDown) {
    ASSERT_TRUE(rest(1, Side::Buy, 48, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 4));
    ASSERT_TRUE(rest(3, Side::Buy, 50, 6));

    const auto order = market(4, Side::Sell, 12, Ioc);
    EXPECT_TRUE(accepted_as(
        engine.submit(order), order,
        {.outcome = SubmitOutcome::FullyFilled, .fills = {{2, 50, 4}, {3, 50, 6}, {1, 48, 2}}}));

    EXPECT_EQ(queue(Side::Buy, 48), ids({1}));
    EXPECT_EQ(remaining_of(1), 8);
    EXPECT_TRUE(book_invariants_hold(book()));
}

// No price is too far away: a market order reaches the worst price the book
// will accept, and is never itself checked against MaxPrice.
TEST_F(MarketOrderTest, AMarketOrderCrossesAtAnyDistance) {
    ASSERT_TRUE(rest(1, Side::Sell, MaxPrice, 10));

    const auto order = market(2, Side::Buy, 10, Ioc);
    EXPECT_TRUE(accepted_as(engine.submit(order), order,
                            {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, MaxPrice, 10}}}));

    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(MarketOrderTest, AMarketOrderLargerThanTheBookFillsWhatExistsAndKillsTheRest) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 60, 5));
    ASSERT_TRUE(rest(3, Side::Buy, 40, 10));

    const auto order = market(4, Side::Buy, 40, Ioc);
    EXPECT_TRUE(accepted_as(engine.submit(order), order,
                            {.outcome = SubmitOutcome::Killed,
                             .fills = {{1, 50, 10}, {2, 60, 5}},
                             .killed = 25,
                             .kill_reason = KillReason::TimeInForce}));

    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_EQ(resting_ids(book(), Side::Buy), ids({3}));
    EXPECT_FALSE(is_live(4));
    EXPECT_TRUE(rejected_with(engine.cancel(4), OrderError::UnknownOrder));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(MarketOrderTest, AMarketOrderThatExactlyExhaustsTheBookIsFullyFilled) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 49, 5));

    const auto order = market(3, Side::Sell, 15, Ioc);
    EXPECT_TRUE(
        accepted_as(engine.submit(order), order,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 49, 5}}}));

    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_EQ(book().live_order_count(), 0);
}

// --- An empty opposite side is an outcome, not a rejection ------------------

TEST_F(MarketOrderTest, AMarketOrderAgainstAnEmptyOppositeSideIsKilledNotRejected) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    const BookSnapshot before = snapshot();

    const auto order = market(2, Side::Buy, 10, Ioc);
    EXPECT_TRUE(accepted_as(
        engine.submit(order), order,
        {.outcome = SubmitOutcome::Killed, .killed = 10, .kill_reason = KillReason::TimeInForce}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(2));
}

TEST_F(MarketOrderTest, AMarketOrderWithoutATimeInForceIsImmediateOrCancel) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 4));

    const auto order = market(2, Side::Buy, 10, Ioc);
    OrderRequest defaulted = order;
    defaulted.time_in_force = std::nullopt;

    EXPECT_TRUE(accepted_as(engine.submit(defaulted), order,
                            {.outcome = SubmitOutcome::Killed,
                             .fills = {{1, 50, 4}},
                             .killed = 6,
                             .kill_reason = KillReason::TimeInForce}));

    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// --- Market and fill-or-kill ------------------------------------------------

TEST_F(MarketOrderTest, AMarketFokFillsCompletelyAtWhateverPricesItTakes) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 70, 10));

    const auto order = market(3, Side::Buy, 20, Fok);
    EXPECT_TRUE(
        accepted_as(engine.submit(order), order,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 10}, {2, 70, 10}}}));

    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

TEST_F(MarketOrderTest, AMarketFokLargerThanTheBookTradesNothing) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 70, 10));
    const BookSnapshot before = snapshot();

    const auto order = market(3, Side::Buy, 21, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(order), order,
        {.outcome = SubmitOutcome::Killed, .killed = 21, .kill_reason = KillReason::Unfillable}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(3));
}

// An empty side is just the case where the fillable quantity is zero, so a FOK
// is still refused as unfillable rather than killed for its time in force.
TEST_F(MarketOrderTest, AMarketFokAgainstAnEmptyOppositeSideIsKilledAsUnfillable) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    const auto order = market(2, Side::Sell, 10, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(order), order,
        {.outcome = SubmitOutcome::Killed, .killed = 10, .kill_reason = KillReason::Unfillable}));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_TRUE(is_spent(2));
}

// --- Malformed market and limit requests ------------------------------------

TEST_F(MarketOrderTest, AMarketGtcOrderIsRejectedAndSpendsNoId) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    EXPECT_TRUE(rejected_with(engine.submit(market(2, Side::Buy, 10, Gtc)),
                              OrderError::InvalidOrderTypeTimeInForce));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

TEST_F(MarketOrderTest, AMarketOrderCarryingAPriceIsRejectedAndSpendsNoId) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    OrderRequest priced = market(2, Side::Buy, 10, Ioc);
    priced.price = 50;
    EXPECT_TRUE(rejected_with(engine.submit(priced), OrderError::MarketOrderCarriesPrice));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

TEST_F(MarketOrderTest, ALimitOrderWithoutAPriceIsRejectedAndSpendsNoId) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    for (const TimeInForce tif : {Gtc, Ioc, Fok}) {
        OrderRequest unpriced = limit(2, Side::Buy, 50, 10, tif);
        unpriced.price = std::nullopt;
        EXPECT_TRUE(rejected_with(engine.submit(unpriced), OrderError::LimitOrderRequiresPrice))
            << name_of(tif);
    }

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

TEST_F(MarketOrderTest, AMarketOrderIsStillBoundByMaxQuantity) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    EXPECT_TRUE(rejected_with(engine.submit(market(2, Side::Buy, MaxQuantity + 1, Ioc)),
                              OrderError::QuantityOutOfRange));
    EXPECT_TRUE(
        rejected_with(engine.submit(market(2, Side::Buy, 0, Ioc)), OrderError::InvalidQuantity));

    EXPECT_TRUE(unchanged_since(before));

    const auto largest = market(2, Side::Buy, MaxQuantity, Ioc);
    EXPECT_TRUE(accepted_as(engine.submit(largest), largest,
                            {.outcome = SubmitOutcome::Killed,
                             .fills = {{1, 50, 10}},
                             .killed = MaxQuantity - 10,
                             .kill_reason = KillReason::TimeInForce}));
}

} // namespace
