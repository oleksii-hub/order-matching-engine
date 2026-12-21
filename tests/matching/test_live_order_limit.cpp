#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>
#include <support/requests.hpp>

#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/order_limits.hpp>
#include <api/submit_result.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

namespace {

using namespace ome;
using namespace ome::test_support;

// The rule is the same at any bound, so the scenarios run against an engine
// whose bound is two orders; the last test shows that a default engine applies
// it at MaxLiveOrders itself.
class LiveOrderLimitTest : public EngineTest {
protected:
    static constexpr std::int64_t bound = 2;
    static constexpr std::int64_t bid_price = 1000;
    static constexpr std::int64_t ask_price = 1010;

    LiveOrderLimitTest() noexcept : EngineTest(EngineConfig{.max_live_orders = bound}) {}

    // Takes the book to exactly the limit with a bid at 1000 and an ask at
    // 1010, both for 10: ids 1 and 2.
    [[nodiscard]] ::testing::AssertionResult at_the_limit() {
        if (auto bid = rest(limit(1, Side::Buy, bid_price, 10, Gtc)); !bid) {
            return bid;
        }
        if (auto ask = rest(limit(2, Side::Sell, ask_price, 10, Gtc)); !ask) {
            return ask;
        }
        if (book().live_order_count() != bound) {
            return ::testing::AssertionFailure()
                   << "expected the book at the limit, it holds " << book().live_order_count();
        }
        return ::testing::AssertionSuccess();
    }
};

TEST_F(LiveOrderLimitTest, TheOrderThatReachesExactlyTheLimitIsAcceptedAndTheNextIsRejected) {
    ASSERT_TRUE(rest(limit(1, Side::Buy, bid_price, 10, Gtc)));
    ASSERT_EQ(book().live_order_count(), bound - 1);

    ASSERT_TRUE(rest(limit(2, Side::Buy, bid_price, 10, Gtc)));
    ASSERT_EQ(book().live_order_count(), bound);

    const BookSnapshot before = snapshot();
    EXPECT_TRUE(rejected_with(engine.submit(limit(3, Side::Buy, bid_price, 10, Gtc)),
                              OrderError::LiveOrdersLimitExceeded));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(3));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(LiveOrderLimitTest, ANonCrossingOrderOnEitherSideIsRejectedAtTheLimit) {
    ASSERT_TRUE(at_the_limit());
    const BookSnapshot before = snapshot();

    EXPECT_TRUE(rejected_with(engine.submit(limit(3, Side::Sell, ask_price + 5, 10, Gtc)),
                              OrderError::LiveOrdersLimitExceeded));
    EXPECT_TRUE(rejected_with(engine.submit(OrderRequest{4, Side::Buy, bid_price - 5, 10}),
                              OrderError::LiveOrdersLimitExceeded));
    // Joining an existing level still adds a live order.
    EXPECT_TRUE(rejected_with(engine.submit(limit(5, Side::Buy, bid_price, 1, Gtc)),
                              OrderError::LiveOrdersLimitExceeded));

    EXPECT_TRUE(unchanged_since(before));
}

// The bound is on live orders, not on orders ever accepted, and a rejected id
// was never spent.
TEST_F(LiveOrderLimitTest, ARejectedOrderIsAcceptedOnceAnOrderLeavesTheBook) {
    ASSERT_TRUE(at_the_limit());
    const auto bid = limit(3, Side::Buy, bid_price, 10, Gtc);
    ASSERT_TRUE(rejected_with(engine.submit(bid), OrderError::LiveOrdersLimitExceeded));

    ASSERT_EQ(engine.cancel(1), Quantity{10});

    EXPECT_TRUE(rest(bid));
    EXPECT_EQ(book().live_order_count(), bound);
}

TEST_F(LiveOrderLimitTest, AFullyFillingTakerIsAcceptedAtTheLimit) {
    ASSERT_TRUE(at_the_limit());

    const auto taker = limit(3, Side::Buy, ask_price, 10, Gtc);
    EXPECT_TRUE(
        accepted_as(engine.submit(taker), taker,
                    {.outcome = SubmitOutcome::FullyFilled, .fills = {{2, ask_price, 10}}}));

    EXPECT_EQ(book().live_order_count(), bound - 1);
    EXPECT_TRUE(book_invariants_hold(book()));
}

// It consumed every maker it traded with before resting, so the count cannot
// rise even though it rests.
TEST_F(LiveOrderLimitTest, APartiallyFillingGtcTakerIsAcceptedAtTheLimit) {
    ASSERT_TRUE(at_the_limit());

    const auto taker = limit(3, Side::Buy, ask_price, 15, Gtc);
    EXPECT_TRUE(accepted_as(
        engine.submit(taker), taker,
        {.outcome = SubmitOutcome::PartiallyFilled, .fills = {{2, ask_price, 10}}, .resting = 5}));

    EXPECT_EQ(remaining_of(3), 5);
    EXPECT_EQ(book().live_order_count(), bound);
    EXPECT_TRUE(book_invariants_hold(book()));
}

// Only a resting order can raise the count, so orders that never rest are
// judged on their own terms at the limit.
TEST_F(LiveOrderLimitTest, OrdersThatCannotRestAreNeverRejectedByTheLimit) {
    ASSERT_TRUE(at_the_limit());

    const auto ioc = limit(3, Side::Buy, bid_price + 5, 5, Ioc);
    EXPECT_TRUE(accepted_as(
        engine.submit(ioc), ioc,
        {.outcome = SubmitOutcome::Killed, .killed = 5, .kill_reason = KillReason::TimeInForce}));

    const auto fok = limit(4, Side::Buy, bid_price + 5, 5, Fok);
    EXPECT_TRUE(accepted_as(
        engine.submit(fok), fok,
        {.outcome = SubmitOutcome::Killed, .killed = 5, .kill_reason = KillReason::Unfillable}));

    const auto sell = market(5, Side::Sell, 4, Ioc);
    EXPECT_TRUE(accepted_as(engine.submit(sell), sell,
                            {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, bid_price, 4}}}));

    const auto buy = market(6, Side::Buy, 3, Fok);
    EXPECT_TRUE(accepted_as(engine.submit(buy), buy,
                            {.outcome = SubmitOutcome::FullyFilled, .fills = {{2, ask_price, 3}}}));

    EXPECT_EQ(book().live_order_count(), bound);
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(LiveOrderLimitTest, APriorityRetainingReplaceIsAcceptedAtTheLimit) {
    ASSERT_TRUE(at_the_limit());

    const auto request = replace_of(1, 3, Side::Buy, bid_price, 6);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 6}}));

    EXPECT_EQ(book().live_order_count(), bound);
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(LiveOrderLimitTest, APriorityLosingReplaceIsAcceptedAtTheLimit) {
    ASSERT_TRUE(at_the_limit());

    const auto moved = replace_of(1, 3, Side::Buy, bid_price + 1, 10);
    EXPECT_TRUE(replaced_as(engine.replace(moved), moved,
                            {.cancelled = 10,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 10}}));

    const auto enlarged = replace_of(3, 4, Side::Buy, bid_price + 1, 20);
    EXPECT_TRUE(replaced_as(engine.replace(enlarged), enlarged,
                            {.cancelled = 10,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 20}}));

    EXPECT_EQ(book().live_order_count(), bound);
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(LiveOrderLimitTest, ACrossingReplaceIsAcceptedAtTheLimit) {
    ASSERT_TRUE(at_the_limit());

    const auto request = replace_of(1, 3, Side::Buy, ask_price, 4);
    EXPECT_TRUE(replaced_as(
        engine.replace(request), request,
        {.cancelled = 10,
         .priority_retained = false,
         .replacement = {.outcome = SubmitOutcome::FullyFilled, .fills = {{2, ask_price, 4}}}}));

    EXPECT_EQ(book().live_order_count(), bound - 1);
    EXPECT_TRUE(book_invariants_hold(book()));
}

// The limit depends on engine state, so every fault in the request itself is
// reported first.
TEST_F(LiveOrderLimitTest, EveryRequestFaultOutranksTheLimit) {
    ASSERT_TRUE(at_the_limit());
    const BookSnapshot before = snapshot();

    const auto bid = [this](auto&& change) {
        OrderRequest request = limit(3, Side::Buy, bid_price, 10, Gtc);
        change(request);
        return engine.submit(request);
    };

    EXPECT_TRUE(rejected_with(bid([](auto& r) { r.id = 1; }), OrderError::DuplicateId));
    EXPECT_TRUE(rejected_with(bid([](auto& r) { r.side = Side{}; }), OrderError::InvalidSide));
    EXPECT_TRUE(rejected_with(bid([](auto& r) { r.price = std::nullopt; }),
                              OrderError::LimitOrderRequiresPrice));
    EXPECT_TRUE(rejected_with(bid([](auto& r) { r.quantity = 0; }), OrderError::InvalidQuantity));
    EXPECT_TRUE(rejected_with(bid([](auto& r) { r.quantity = MaxQuantity + 1; }),
                              OrderError::QuantityOutOfRange));
    EXPECT_TRUE(rejected_with(bid([](auto& r) { r.price = 0; }), OrderError::InvalidPrice));
    EXPECT_TRUE(
        rejected_with(bid([](auto& r) { r.price = MaxPrice + 1; }), OrderError::PriceOutOfRange));
    EXPECT_TRUE(rejected_with(bid([](auto&) {}), OrderError::LiveOrdersLimitExceeded));

    EXPECT_TRUE(unchanged_since(before));
}

// MaxLiveOrders is a real bound, not the maximum of a type: a default engine
// filled to it rejects the next order that would rest.
TEST(DefaultLiveOrderLimitTest, ADefaultEngineRejectsTheOrderBeyondMaxLiveOrders) {
    // Spread over many levels: a checked standard library tracks every live
    // iterator into a list, so one level a million orders deep crawls.
    constexpr std::int64_t orders_per_level = 500;

    MatchingEngine engine;
    for (std::int64_t n = 0; n < MaxLiveOrders; ++n) {
        const auto id = static_cast<std::uint64_t>(n) + 1;
        const std::int64_t price = MaxPrice - n / orders_per_level;
        ASSERT_TRUE(engine.submit(limit(id, Side::Sell, price, 1, Gtc))) << "order " << id;
    }
    ASSERT_EQ(engine.book().live_order_count(), MaxLiveOrders);

    const auto beyond = static_cast<std::uint64_t>(MaxLiveOrders) + 1;
    EXPECT_TRUE(rejected_with(engine.submit(limit(beyond, Side::Sell, MaxPrice, 1, Gtc)),
                              OrderError::LiveOrdersLimitExceeded));
    EXPECT_EQ(engine.book().live_order_count(), MaxLiveOrders);
}

} // namespace
