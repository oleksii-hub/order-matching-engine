#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>
#include <support/requests.hpp>

#include <api/order_error.hpp>
#include <api/order_limits.hpp>
#include <api/replace_request.hpp>
#include <api/submit_result.hpp>
#include <core/order.hpp>
#include <core/order_type.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

class ReplaceTest : public EngineTest {
protected:
    // A resting order whose original quantity is Q and which has executed E,
    // so Q - E remains: ask 1 at 50 for 10, of which a buyer (id 2) took 4.
    [[nodiscard]] ::testing::AssertionResult partially_executed_ask() {
        if (auto rested = rest(1, Side::Sell, 50, 10); !rested) {
            return rested;
        }
        const auto taker = limit(2, Side::Buy, 50, 4, Gtc);
        return accepted_as(engine.submit(taker), taker,
                           {.outcome = SubmitOutcome::FullyFilled, .fills = {{1, 50, 4}}});
    }

    // The book as it was, with the original swapped for the replacement in
    // the same queue slot and nothing else touched.
    [[nodiscard]] static BookSnapshot with_order_swapped(BookSnapshot book, std::uint64_t original,
                                                         const Order& replacement) {
        for (auto* side : {&book.bids, &book.asks}) {
            for (Order& order : *side) {
                if (order.id() == OrderId{original}) {
                    order = replacement;
                }
            }
        }
        return book;
    }
};

// --- Priority retained ------------------------------------------------------

TEST_F(ReplaceTest, AQuantityDecreaseAtTheSamePriceKeepsQueuePosition) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));

    const auto request = replace_of(1, 3, Side::Sell, 50, 6);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 6}}));
    EXPECT_EQ(queue(Side::Sell, 50), ids({3, 2}));
    EXPECT_TRUE(book_invariants_hold(book()));

    // The proof of position is the next match: the amended order fills first.
    const auto taker = limit(4, Side::Buy, 50, 6, Gtc);
    EXPECT_TRUE(accepted_as(engine.submit(taker), taker,
                            {.outcome = SubmitOutcome::FullyFilled, .fills = {{3, 50, 6}}}));
    EXPECT_EQ(queue(Side::Sell, 50), ids({2}));
}

TEST_F(ReplaceTest, ARetainingReplaceMovesNoOtherOrder) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(4, Side::Buy, 49, 10));
    ASSERT_TRUE(rest(5, Side::Sell, 55, 10));
    const BookSnapshot before = snapshot();

    const auto request = replace_of(2, 6, Side::Buy, 50, 3);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 3}}));

    EXPECT_TRUE(unchanged_since(
        with_order_swapped(before, 2, Order{OrderId{6}, Side::Buy, Price{50}, Quantity{3}})));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(ReplaceTest, AnUnchangedReplaceKeepsQueuePositionAndChangesOnlyTheId) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    const auto request = replace_of(1, 3, Side::Sell, 50, 10);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 10}}));

    EXPECT_TRUE(unchanged_since(
        with_order_swapped(before, 1, Order{OrderId{3}, Side::Sell, Price{50}, Quantity{10}})));
    EXPECT_FALSE(is_live(1));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// --- Priority lost ----------------------------------------------------------

TEST_F(ReplaceTest, AQuantityIncreaseLosesQueuePosition) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));

    const auto request = replace_of(1, 3, Side::Sell, 50, 15);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 15}}));
    EXPECT_EQ(queue(Side::Sell, 50), ids({2, 3}));
    EXPECT_TRUE(book_invariants_hold(book()));

    // The order that arrived later now fills first.
    const auto taker = limit(4, Side::Buy, 50, 10, Gtc);
    EXPECT_TRUE(accepted_as(engine.submit(taker), taker,
                            {.outcome = SubmitOutcome::FullyFilled, .fills = {{2, 50, 10}}}));
}

// Priority belongs to a place in one level's queue; moving to another level,
// even one that crosses nothing, leaves no place to keep.
TEST_F(ReplaceTest, APriceChangeThatCrossesNothingStillLosesPosition) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(3, Side::Buy, 45, 10));

    const auto request = replace_of(1, 4, Side::Sell, 51, 10);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 10}}));

    EXPECT_EQ(level_prices(book(), Side::Sell), std::vector{Price{51}});
    EXPECT_EQ(queue(Side::Sell, 51), ids({2, 4}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// Moving away and straight back does not restore the old position either.
TEST_F(ReplaceTest, ReturningToTheOriginalPriceDoesNotRestorePosition) {
    ASSERT_TRUE(rest(1, Side::Buy, 50, 10));
    ASSERT_TRUE(rest(2, Side::Buy, 50, 10));

    ASSERT_TRUE(engine.replace(replace_of(1, 3, Side::Buy, 49, 10)));
    const auto back = replace_of(3, 4, Side::Buy, 50, 10);
    EXPECT_TRUE(replaced_as(engine.replace(back), back,
                            {.cancelled = 10,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 10}}));

    EXPECT_EQ(queue(Side::Buy, 50), ids({2, 4}));
    EXPECT_EQ(level_prices(book(), Side::Buy), std::vector{Price{50}});
}

TEST_F(ReplaceTest, APriceChangeThatCrossesTradesAndRestsTheRemainder) {
    ASSERT_TRUE(rest(1, Side::Buy, 48, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 4));
    ASSERT_TRUE(rest(3, Side::Sell, 51, 10));

    const auto request = replace_of(1, 4, Side::Buy, 50, 10);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 10,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::PartiallyFilled,
                                             .fills = {{2, 50, 4}},
                                             .resting = 6}}));

    EXPECT_EQ(queue(Side::Buy, 50), ids({4}));
    EXPECT_EQ(remaining_of(4), 6);
    EXPECT_EQ(original_of(4), 10);
    EXPECT_EQ(queue(Side::Sell, 51), ids({3}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(ReplaceTest, AReplaceThatCrossesOnItsNewPriceFullyFillsAndNeverRests) {
    ASSERT_TRUE(rest(1, Side::Buy, 48, 5));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));

    const auto request = replace_of(1, 3, Side::Buy, 50, 5);
    EXPECT_TRUE(replaced_as(
        engine.replace(request), request,
        {.cancelled = 5,
         .priority_retained = false,
         .replacement = {.outcome = SubmitOutcome::FullyFilled, .fills = {{2, 50, 5}}}}));

    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_FALSE(is_live(3));
    EXPECT_TRUE(rejected_with(engine.cancel(3), OrderError::UnknownOrder));
    EXPECT_EQ(remaining_of(2), 5);
    EXPECT_TRUE(book_invariants_hold(book()));
}

// --- Leaves quantity --------------------------------------------------------
//
// The original (Q = 10) has executed E = 4. A replace carries the new total T,
// and the replacement lives with L = T - E: the 4 already traded belong to the
// original and must never trade again.

TEST_F(ReplaceTest, ADecreaseOnAPartiallyExecutedOrderLeavesTotalMinusExecuted) {
    ASSERT_TRUE(partially_executed_ask());

    const auto request = replace_of(1, 3, Side::Sell, 50, 8);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 6,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 4}}));
    EXPECT_EQ(remaining_of(3), 4);
    EXPECT_EQ(original_of(3), 4);

    const auto taker = limit(4, Side::Buy, 50, 10, Gtc);
    EXPECT_TRUE(accepted_as(
        engine.submit(taker), taker,
        {.outcome = SubmitOutcome::PartiallyFilled, .fills = {{3, 50, 4}}, .resting = 6}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(ReplaceTest, AnIncreaseOnAPartiallyExecutedOrderLeavesTotalMinusExecuted) {
    ASSERT_TRUE(partially_executed_ask());

    const auto request = replace_of(1, 3, Side::Sell, 50, 15);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 6,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 11}}));
    EXPECT_EQ(remaining_of(3), 11);
    EXPECT_EQ(original_of(3), 11);
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(ReplaceTest, ACrossingPriceChangeOnAPartiallyExecutedOrderTradesOnlyTheLeaves) {
    ASSERT_TRUE(partially_executed_ask());
    ASSERT_TRUE(rest(5, Side::Buy, 47, 100));

    const auto request = replace_of(1, 3, Side::Sell, 47, 10);
    EXPECT_TRUE(replaced_as(
        engine.replace(request), request,
        {.cancelled = 6,
         .priority_retained = false,
         .replacement = {.outcome = SubmitOutcome::FullyFilled, .fills = {{5, 47, 6}}}}));

    EXPECT_EQ(remaining_of(5), 94);
    EXPECT_TRUE(is_empty(book(), Side::Sell));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// What an order executed as a taker, before it came to rest, counts towards E
// exactly as what it executed as a maker does.
TEST_F(ReplaceTest, QuantityExecutedOnEntryCountsAsExecutedOnReplace) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 4));
    const auto entry = limit(2, Side::Buy, 50, 10, Gtc);
    ASSERT_TRUE(accepted_as(
        engine.submit(entry), entry,
        {.outcome = SubmitOutcome::PartiallyFilled, .fills = {{1, 50, 4}}, .resting = 6}));
    ASSERT_TRUE(rest(3, Side::Sell, 52, 100));

    const auto request = replace_of(2, 4, Side::Buy, 52, 10);
    EXPECT_TRUE(replaced_as(
        engine.replace(request), request,
        {.cancelled = 6,
         .priority_retained = false,
         .replacement = {.outcome = SubmitOutcome::FullyFilled, .fills = {{3, 52, 6}}}}));

    EXPECT_EQ(remaining_of(3), 94);
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(book_invariants_hold(book()));
}

// T = E + 1 is the smallest total that still leaves something to rest.
TEST_F(ReplaceTest, ATotalOneAboveExecutedLeavesASingleUnit) {
    ASSERT_TRUE(partially_executed_ask());

    const auto request = replace_of(1, 3, Side::Sell, 50, 5);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 6,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 1}}));
    EXPECT_EQ(remaining_of(3), 1);
}

// Retention compares T with the original total Q, not with what remains.
TEST_F(ReplaceTest, ATotalEqualToTheOriginalTotalRetainsAndOneMoreLoses) {
    ASSERT_TRUE(partially_executed_ask());
    ASSERT_TRUE(rest(5, Side::Sell, 50, 10));

    const auto same_total = replace_of(1, 3, Side::Sell, 50, 10);
    EXPECT_TRUE(replaced_as(engine.replace(same_total), same_total,
                            {.cancelled = 6,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 6}}));
    EXPECT_EQ(queue(Side::Sell, 50), ids({3, 5}));

    // The replacement's own total is now 6, so 7 is an increase.
    const auto one_more = replace_of(3, 4, Side::Sell, 50, 7);
    EXPECT_TRUE(replaced_as(engine.replace(one_more), one_more,
                            {.cancelled = 6,
                             .priority_retained = false,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 7}}));
    EXPECT_EQ(queue(Side::Sell, 50), ids({5, 4}));
    EXPECT_TRUE(book_invariants_hold(book()));
}

TEST_F(ReplaceTest, QuantityIsConservedForBothIds) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const auto first_taker = submit(limit(2, Side::Buy, 50, 4, Gtc));
    ASSERT_EQ(first_taker.trades().size(), 1u);
    ASSERT_TRUE(rest(5, Side::Buy, 49, 3));

    const auto request = replace_of(1, 3, Side::Sell, 49, 12);
    const auto replaced = engine.replace(request);
    ASSERT_TRUE(replaced.has_value());

    const std::int64_t original_executed = first_taker.trades().front().quantity.value();
    EXPECT_EQ(original_executed + replaced->cancelled_quantity().value(), 10)
        << "original: executed plus cancelled";

    const SubmitResult& replacement = replaced->replacement();
    std::int64_t replacement_executed = 0;
    for (const auto& trade : replacement.trades()) {
        replacement_executed += trade.quantity.value();
    }
    EXPECT_EQ(replacement_executed + replacement.resting_quantity().value() +
                  replacement.killed_quantity().value(),
              12 - 4)
        << "replacement: executed, resting and killed against its leaves";
    EXPECT_EQ(replacement_executed, 3);
    EXPECT_EQ(remaining_of(3), 5);
    EXPECT_EQ(original_of(3), 8);
}

// --- The original id afterwards ---------------------------------------------

TEST_F(ReplaceTest, AfterARetainingReplaceOnlyTheNewIdCanBeCancelled) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(engine.replace(replace_of(1, 2, Side::Sell, 50, 7)));

    EXPECT_TRUE(rejected_with(engine.cancel(1), OrderError::UnknownOrder));
    EXPECT_EQ(engine.cancel(2), Quantity{7});
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

TEST_F(ReplaceTest, AfterALosingReplaceOnlyTheNewIdCanBeCancelled) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(engine.replace(replace_of(1, 2, Side::Sell, 52, 12)));

    EXPECT_TRUE(rejected_with(engine.cancel(1), OrderError::UnknownOrder));
    EXPECT_EQ(engine.cancel(2), Quantity{12});
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

TEST_F(ReplaceTest, TheOriginalIdStaysSpentForever) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(engine.replace(replace_of(1, 2, Side::Sell, 50, 10)));

    EXPECT_TRUE(is_spent(1));
    EXPECT_TRUE(is_spent(2));
}

// --- Rejections -------------------------------------------------------------

TEST_F(ReplaceTest, AReplaceOfAnIdThatIsNotLiveIsRejected) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 51, 10));

    // 1 is filled, 2 cancelled, 3 replaced, 4 a filled taker, 6 killed on entry.
    submit(limit(4, Side::Buy, 50, 10, Gtc));
    ASSERT_EQ(engine.cancel(2), Quantity{10});
    ASSERT_TRUE(engine.replace(replace_of(3, 5, Side::Sell, 51, 10)));
    submit(limit(6, Side::Buy, 40, 10, Ioc));
    const BookSnapshot before = snapshot();

    for (const std::uint64_t original : {99u, 1u, 2u, 3u, 4u, 6u}) {
        EXPECT_TRUE(rejected_with(engine.replace(replace_of(original, 7, Side::Sell, 51, 10)),
                                  OrderError::UnknownOriginalOrder))
            << "original " << original;
    }

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(7));
}

TEST_F(ReplaceTest, AReplaceUnderASpentIdIsRejectedAsADuplicate) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 52, 10));
    submit(limit(4, Side::Buy, 50, 10, Gtc));
    ASSERT_EQ(engine.cancel(3), Quantity{10});
    submit(limit(5, Side::Buy, 40, 10, Ioc));
    const BookSnapshot before = snapshot();

    // The live original itself, a filled maker, a cancelled order, a killed
    // IOC and a filled taker.
    for (const std::uint64_t spent : {2u, 1u, 3u, 5u, 4u}) {
        EXPECT_TRUE(rejected_with(engine.replace(replace_of(2, spent, Side::Sell, 51, 5)),
                                  OrderError::DuplicateId))
            << "new id " << spent;
    }

    EXPECT_TRUE(unchanged_since(before));
}

TEST_F(ReplaceTest, ASideChangeIsRejected) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    EXPECT_TRUE(rejected_with(engine.replace(replace_of(1, 2, Side::Buy, 50, 10)),
                              OrderError::SideChangeOnReplace));

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

TEST_F(ReplaceTest, AReplacementThatIsNotAGtcLimitOrderIsRejected) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    const BookSnapshot before = snapshot();

    for (const auto& replacement :
         {limit(2, Side::Sell, 50, 10, Ioc), limit(2, Side::Sell, 50, 10, Fok),
          market(2, Side::Sell, 10, Ioc), market(2, Side::Sell, 10, Fok),
          market(2, Side::Sell, 10, Gtc)}) {
        EXPECT_TRUE(rejected_with(engine.replace(ReplaceRequest{1, replacement}),
                                  OrderError::InvalidOrderTypeTimeInForce))
            << describe(replacement);
    }

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(2));
}

TEST_F(ReplaceTest, ANewTotalAtOrBelowTheExecutedQuantityIsRejected) {
    ASSERT_TRUE(partially_executed_ask());
    const BookSnapshot before = snapshot();

    for (const std::int64_t total : {4, 3, 1}) {
        EXPECT_TRUE(rejected_with(engine.replace(replace_of(1, 3, Side::Sell, 50, total)),
                                  OrderError::ReplaceQuantityBelowExecuted))
            << "total " << total;
    }

    EXPECT_TRUE(unchanged_since(before));
    EXPECT_FALSE(is_spent(3));
}

// Every way a replace can be refused, against a book where the original sits
// in the middle of its queue and has partly executed: each must leave the book
// exactly as it was, the original live in its place, and the new id unspent.
TEST_F(ReplaceTest, EveryRejectionLeavesTheBookAndTheOriginalsPlaceUntouched) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(3, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(4, Side::Buy, 45, 10));
    ASSERT_TRUE(engine.replace(replace_of(2, 5, Side::Sell, 50, 10)));
    submit(limit(6, Side::Buy, 50, 14, Gtc));
    ASSERT_EQ(queue(Side::Sell, 50), ids({5, 3}));
    ASSERT_EQ(remaining_of(5), 6);
    const BookSnapshot before = snapshot();

    struct Case {
        ReplaceRequest request;
        OrderError expected;
    };

    auto with = [](OrderRequest replacement, auto&& change) {
        change(replacement);
        return ReplaceRequest{5, replacement};
    };
    const OrderRequest valid = limit(7, Side::Sell, 50, 8, Gtc);

    const std::vector<Case> cases{
        {replace_of(5, 3, Side::Sell, 50, 8), OrderError::DuplicateId},
        {replace_of(5, 6, Side::Sell, 50, 8), OrderError::DuplicateId},
        {replace_of(1, 7, Side::Sell, 50, 8), OrderError::UnknownOriginalOrder},
        {with(valid, [](auto& r) { r.side = Side{}; }), OrderError::InvalidSide},
        {with(valid, [](auto& r) { r.time_in_force = Ioc; }),
         OrderError::InvalidOrderTypeTimeInForce},
        {with(valid, [](auto& r) { r.type = OrderType{}; }),
         OrderError::InvalidOrderTypeTimeInForce},
        {with(valid, [](auto& r) { r.price = std::nullopt; }), OrderError::LimitOrderRequiresPrice},
        {with(valid, [](auto& r) { r.quantity = 0; }), OrderError::InvalidQuantity},
        {with(valid, [](auto& r) { r.quantity = MaxQuantity + 1; }),
         OrderError::QuantityOutOfRange},
        {with(valid, [](auto& r) { r.price = 0; }), OrderError::InvalidPrice},
        {with(valid, [](auto& r) { r.price = MaxPrice + 1; }), OrderError::PriceOutOfRange},
        {with(valid, [](auto& r) { r.side = Side::Buy; }), OrderError::SideChangeOnReplace},
        {with(valid, [](auto& r) { r.quantity = 4; }), OrderError::ReplaceQuantityBelowExecuted},
    };

    for (const Case& each : cases) {
        SCOPED_TRACE(describe(each.request));
        EXPECT_TRUE(rejected_with(engine.replace(each.request), each.expected));
        EXPECT_TRUE(unchanged_since(before));
    }

    EXPECT_FALSE(is_spent(7));
    EXPECT_EQ(queue(Side::Sell, 50), ids({5, 3}));
    EXPECT_TRUE(book_invariants_hold(book()));

    // And the original is still a perfectly ordinary live order.
    const auto request = replace_of(5, 7, Side::Sell, 50, 8);
    EXPECT_TRUE(replaced_as(engine.replace(request), request,
                            {.cancelled = 6,
                             .priority_retained = true,
                             .replacement = {.outcome = SubmitOutcome::Rested, .resting = 4}}));
    EXPECT_EQ(queue(Side::Sell, 50), ids({7, 3}));
}

} // namespace
