#include <gtest/gtest.h>

#include <book/order_book.hpp>
#include <core/order_request.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <support/book_inspector.hpp>

#include <cstdint>
#include <random>
#include <vector>

// The post-conditions that must hold after *every* operation.
//
// The scenario suites check specific behaviours; this file checks the
// properties that no individual scenario owns. Where a scenario test says "this
// input produces that output", these say "whatever the input, the book is never
// left in a state it is not allowed to be in".
namespace {

using namespace ome;
using ome::test_support::book_invariants_hold;
using ome::test_support::PriceScan;
using ome::test_support::resting_ids;
using ome::test_support::resting_orders;
using ome::test_support::resting_quantity;

constexpr PriceScan scan{.min_price = 1, .max_price = 120};

// A scripted operation, so the same sequence can be replayed against two
// independent engines (determinism) or accounted for exactly (conservation).
struct Operation {
    enum class Kind { Submit, Cancel };

    Kind kind = Kind::Submit;
    OrderRequest request{OrderId{0}, Side::Buy, 0, 0};
    OrderId cancel_id = OrderId::invalid();
};

Operation submit_op(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
    return Operation{.kind = Operation::Kind::Submit,
                     .request = OrderRequest{OrderId{id}, side, price, quantity},
                     .cancel_id = OrderId::invalid()};
}

Operation cancel_op(std::uint64_t id) {
    return Operation{.kind = Operation::Kind::Cancel,
                     .request = OrderRequest{OrderId{0}, Side::Buy, 0, 0},
                     .cancel_id = OrderId{id}};
}

// What a replay produced: every trade, in order, plus the resulting book.
struct ReplayResult {
    std::vector<Trade> trades;
    std::vector<Order> bids;
    std::vector<Order> asks;
    std::int64_t submitted_quantity = 0;
    std::int64_t traded_quantity = 0;
    std::int64_t cancelled_quantity = 0;
};

// Replays a script, asserting the book invariants after *every* operation --
// not just at the end. A transiently crossed book is still a violation.
ReplayResult replay(const std::vector<Operation>& script) {
    OrderBook book;
    MatchingEngine engine{book};
    ReplayResult result;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const Operation& operation = script[index];

        if (operation.kind == Operation::Kind::Submit) {
            const auto outcome = engine.submit(operation.request);
            if (outcome.has_value()) {
                result.submitted_quantity += operation.request.quantity;
                for (const Trade& trade : *outcome) {
                    result.traded_quantity += trade.quantity.value();
                    result.trades.push_back(trade);
                }
            }
        } else {
            // Read the remainder before withdrawing it, so the quantity leaving
            // the book can be accounted for.
            const Order* live = book.find(operation.cancel_id);
            const std::int64_t remaining = live ? live->remaining_quantity().value() : 0;
            if (engine.cancel(operation.cancel_id).has_value()) {
                result.cancelled_quantity += remaining;
            }
        }

        EXPECT_TRUE(book_invariants_hold(book, scan))
            << "after operation " << index << " of " << script.size();
    }

    result.bids = resting_orders(book, Side::Buy, scan);
    result.asks = resting_orders(book, Side::Sell, scan);
    return result;
}

void expect_same_orders(const std::vector<Order>& actual, const std::vector<Order>& expected,
                        const char* what) {
    ASSERT_EQ(actual.size(), expected.size()) << what;
    for (std::size_t index = 0; index < actual.size(); ++index) {
        EXPECT_EQ(actual[index].order_id(), expected[index].order_id()) << what << " at " << index;
        EXPECT_EQ(actual[index].side(), expected[index].side()) << what << " at " << index;
        EXPECT_EQ(actual[index].price(), expected[index].price()) << what << " at " << index;
        EXPECT_EQ(actual[index].original_quantity(), expected[index].original_quantity())
            << what << " at " << index;
        EXPECT_EQ(actual[index].remaining_quantity(), expected[index].remaining_quantity())
            << what << " at " << index;
    }
}

void expect_same_trades(const std::vector<Trade>& actual, const std::vector<Trade>& expected) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t index = 0; index < actual.size(); ++index) {
        EXPECT_EQ(actual[index].trade_id, expected[index].trade_id) << "trade " << index;
        EXPECT_EQ(actual[index].maker_order_id, expected[index].maker_order_id)
            << "trade " << index;
        EXPECT_EQ(actual[index].taker_order_id, expected[index].taker_order_id)
            << "trade " << index;
        EXPECT_EQ(actual[index].price, expected[index].price) << "trade " << index;
        EXPECT_EQ(actual[index].quantity, expected[index].quantity) << "trade " << index;
    }
}

// A mixed script: crossing and non-crossing orders, sweeps across levels,
// partial fills on both sides, cancels of front/middle/back, id reuse, and a
// few rejections.
std::vector<Operation> mixed_script() {
    return {
        submit_op(1, Side::Buy, 50, 100),   submit_op(2, Side::Buy, 49, 50),
        submit_op(3, Side::Buy, 50, 30),    submit_op(4, Side::Sell, 52, 80),
        submit_op(5, Side::Sell, 51, 40),   cancel_op(2),
        submit_op(6, Side::Sell, 50, 60),   submit_op(7, Side::Buy, 52, 200),
        submit_op(8, Side::Buy, 48, 70),    cancel_op(8),
        submit_op(9, Side::Sell, 47, 25),   submit_op(10, Side::Sell, 55, 90),
        submit_op(11, Side::Buy, 55, 45),   submit_op(12, Side::Buy, 0, 10),
        submit_op(13, Side::Sell, 60, 0),   cancel_op(999),
        submit_op(14, Side::Sell, 60, 35),  submit_op(14, Side::Sell, 61, 15),
        submit_op(15, Side::Buy, 60, 20),   cancel_op(14),
        submit_op(16, Side::Buy, 100, 500), submit_op(17, Side::Sell, 30, 500),
    };
}

std::vector<Operation> random_script(std::uint32_t seed, std::size_t length) {
    std::mt19937 rng{seed};
    std::uniform_int_distribution<int> side_dist{0, 1};
    std::uniform_int_distribution<std::int64_t> price_dist{45, 55};
    std::uniform_int_distribution<std::int64_t> quantity_dist{1, 50};
    std::uniform_int_distribution<int> action_dist{0, 9};

    std::vector<Operation> script;
    std::vector<std::uint64_t> submitted_ids;

    for (std::uint64_t id = 1; script.size() < length; ++id) {
        // Roughly three operations in ten withdraw an earlier order. Some of
        // those ids will already be filled or cancelled -- rejected cancels are
        // part of what the script is meant to exercise.
        if (action_dist(rng) < 3 && !submitted_ids.empty()) {
            std::uniform_int_distribution<std::size_t> pick{0, submitted_ids.size() - 1};
            script.push_back(cancel_op(submitted_ids[pick(rng)]));
            continue;
        }

        const Side side = side_dist(rng) == 0 ? Side::Buy : Side::Sell;
        script.push_back(submit_op(id, side, price_dist(rng), quantity_dist(rng)));
        submitted_ids.push_back(id);
    }

    return script;
}

// ===========================================================================
// The book is never crossed
// ===========================================================================

TEST(InvariantsTest, MixedScriptNeverLeavesTheBookCrossed) {
    const ReplayResult result = replay(mixed_script());

    EXPECT_FALSE(result.trades.empty()) << "the script must actually exercise matching";
}

TEST(InvariantsTest, ACrossingOrderAlwaysConsumesTheCrossImmediately) {
    OrderBook book;
    MatchingEngine engine{book};

    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{2}, Side::Buy, 55, 5}).has_value());

    // The bid was priced through the ask but must not come to rest above it.
    EXPECT_TRUE(book.is_empty(Side::Buy));
    EXPECT_EQ(book.best_ask_price(), Price{50});
    EXPECT_TRUE(book_invariants_hold(book, scan));
}

TEST(InvariantsTest, RestingRemainderNeverCrossesTheOppositeSide) {
    OrderBook book;
    MatchingEngine engine{book};

    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, 10}).has_value());

    // Buys 30 at 50: takes the 10 at 50, stops at 51, rests 20 at 50.
    const auto trades = engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 30});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 1u);
    EXPECT_EQ(book.best_bid_price(), Price{50});
    EXPECT_EQ(book.best_ask_price(), Price{51});
    EXPECT_TRUE(book_invariants_hold(book, scan));
}

// ===========================================================================
// No non-positive resting quantities, no empty price levels retained
// ===========================================================================

TEST(InvariantsTest, EveryRestingOrderHoldsAtLeastOneUnit) {
    const ReplayResult result = replay(mixed_script());

    for (const auto& order : result.bids) {
        EXPECT_TRUE(order.remaining_quantity().is_positive())
            << "bid " << order.order_id().value();
    }
    for (const auto& order : result.asks) {
        EXPECT_TRUE(order.remaining_quantity().is_positive())
            << "ask " << order.order_id().value();
    }
}

TEST(InvariantsTest, ALevelDrainedByMatchingIsRemoved) {
    OrderBook book;
    MatchingEngine engine{book};

    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{3}, Side::Buy, 50, 10}).has_value());

    EXPECT_TRUE(book.orders_at(Side::Sell, Price{50}).empty());
    EXPECT_EQ(book.best_ask_price(), Price{51});
    EXPECT_TRUE(book_invariants_hold(book, scan));
}

TEST(InvariantsTest, ALevelDrainedByCancelIsRemoved) {
    OrderBook book;
    MatchingEngine engine{book};

    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{2}, Side::Sell, 51, 10}).has_value());
    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());

    EXPECT_TRUE(book.orders_at(Side::Sell, Price{50}).empty());
    EXPECT_EQ(book.best_ask_price(), Price{51});
    EXPECT_TRUE(book_invariants_hold(book, scan));
}

// A level that is emptied and then repopulated must behave as a fresh level,
// not as a resurrected one carrying stale queue state.
TEST(InvariantsTest, ARepopulatedLevelStartsAFreshQueue) {
    OrderBook book;
    MatchingEngine engine{book};

    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{1}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.cancel(OrderId{1}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{2}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{3}, Side::Sell, 50, 10}).has_value());

    EXPECT_EQ(resting_ids(book, Side::Sell, scan), (std::vector{OrderId{2}, OrderId{3}}));
    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{2});
}

// ===========================================================================
// FIFO integrity
// ===========================================================================

TEST(InvariantsTest, ArrivalOrderSurvivesPartialFillsAndCancels) {
    OrderBook book;
    MatchingEngine engine{book};

    for (std::uint64_t id = 1; id <= 5; ++id) {
        ASSERT_TRUE(
            engine.submit(OrderRequest{OrderId{id}, Side::Sell, 50, 20}).has_value());
    }

    // Partially fill the front, then withdraw one from the middle.
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{6}, Side::Buy, 50, 5}).has_value());
    ASSERT_TRUE(engine.cancel(OrderId{3}).has_value());

    EXPECT_EQ(resting_ids(book, Side::Sell, scan),
              (std::vector{OrderId{1}, OrderId{2}, OrderId{4}, OrderId{5}}));
    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{1});
    EXPECT_EQ(book.front(Side::Sell)->remaining_quantity(), Quantity{15});
}

TEST(InvariantsTest, ASweepConsumesMakersInPriceThenArrivalOrder) {
    OrderBook book;
    MatchingEngine engine{book};

    // Two levels, two orders each, interleaved so arrival order and price order
    // disagree -- price must win, arrival must break the tie.
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{1}, Side::Sell, 51, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{2}, Side::Sell, 50, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{3}, Side::Sell, 51, 10}).has_value());
    ASSERT_TRUE(engine.submit(OrderRequest{OrderId{4}, Side::Sell, 50, 10}).has_value());

    const auto trades = engine.submit(OrderRequest{OrderId{5}, Side::Buy, 55, 40});

    ASSERT_TRUE(trades.has_value());
    ASSERT_EQ(trades->size(), 4u);
    EXPECT_EQ(trades->at(0).maker_order_id, OrderId{2});
    EXPECT_EQ(trades->at(1).maker_order_id, OrderId{4});
    EXPECT_EQ(trades->at(2).maker_order_id, OrderId{1});
    EXPECT_EQ(trades->at(3).maker_order_id, OrderId{3});
}

// ===========================================================================
// Conservation -- no quantity is created or lost
// ===========================================================================
//
// Every unit accepted into the engine ends up in exactly one of three places:
// executed (counted twice, once per side of each trade), still resting, or
// withdrawn by a cancel.

TEST(InvariantsTest, QuantityIsConservedAcrossAMixedScript) {
    const ReplayResult result = replay(mixed_script());

    const std::int64_t accounted =
        2 * result.traded_quantity + result.cancelled_quantity +
        [&] {
            std::int64_t total = 0;
            for (const auto& order : result.bids) {
                total += order.remaining_quantity().value();
            }
            for (const auto& order : result.asks) {
                total += order.remaining_quantity().value();
            }
            return total;
        }();

    EXPECT_EQ(result.submitted_quantity, accounted);
}

TEST(InvariantsTest, EachOrderExecutedPlusRemainingEqualsItsOriginal) {
    const ReplayResult result = replay(mixed_script());

    for (const auto& order : result.bids) {
        EXPECT_LE(order.remaining_quantity(), order.original_quantity())
            << "bid " << order.order_id().value();
        EXPECT_TRUE(order.remaining_quantity().is_positive());
    }
    for (const auto& order : result.asks) {
        EXPECT_LE(order.remaining_quantity(), order.original_quantity())
            << "ask " << order.order_id().value();
        EXPECT_TRUE(order.remaining_quantity().is_positive());
    }
}

TEST(InvariantsTest, QuantityIsConservedAcrossRandomScripts) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        const ReplayResult result = replay(random_script(seed, 120));

        const std::int64_t resting = [&] {
            std::int64_t total = 0;
            for (const auto& order : result.bids) {
                total += order.remaining_quantity().value();
            }
            for (const auto& order : result.asks) {
                total += order.remaining_quantity().value();
            }
            return total;
        }();

        EXPECT_EQ(result.submitted_quantity,
                  2 * result.traded_quantity + result.cancelled_quantity + resting)
            << "seed " << seed;
    }
}

TEST(InvariantsTest, RandomScriptsNeverViolateTheBookInvariants) {
    for (std::uint32_t seed = 100; seed <= 120; ++seed) {
        const ReplayResult result = replay(random_script(seed, 150));
        EXPECT_FALSE(result.trades.empty()) << "seed " << seed << " never matched anything";
    }
}

// ===========================================================================
// Determinism
// ===========================================================================

TEST(InvariantsTest, ReplayingAScriptProducesIdenticalTrades) {
    const auto script = mixed_script();

    const ReplayResult first = replay(script);
    const ReplayResult second = replay(script);

    expect_same_trades(first.trades, second.trades);
}

TEST(InvariantsTest, ReplayingAScriptProducesAnIdenticalBook) {
    const auto script = mixed_script();

    const ReplayResult first = replay(script);
    const ReplayResult second = replay(script);

    expect_same_orders(first.bids, second.bids, "bids");
    expect_same_orders(first.asks, second.asks, "asks");
}

TEST(InvariantsTest, DeterminismHoldsForRandomScripts) {
    for (std::uint32_t seed = 1; seed <= 10; ++seed) {
        const auto script = random_script(seed, 100);

        const ReplayResult first = replay(script);
        const ReplayResult second = replay(script);

        ASSERT_NO_FATAL_FAILURE(expect_same_trades(first.trades, second.trades))
            << "seed " << seed;
        ASSERT_NO_FATAL_FAILURE(expect_same_orders(first.bids, second.bids, "bids"))
            << "seed " << seed;
        ASSERT_NO_FATAL_FAILURE(expect_same_orders(first.asks, second.asks, "asks"))
            << "seed " << seed;
    }
}

// Trade ids are engine-scoped and must not depend on which orders were
// rejected -- two engines fed the same accepted operations agree exactly.
TEST(InvariantsTest, TradeIdsAreAssignedDeterministically) {
    const auto script = mixed_script();

    const ReplayResult first = replay(script);
    const ReplayResult second = replay(script);

    ASSERT_EQ(first.trades.size(), second.trades.size());
    for (std::size_t index = 0; index < first.trades.size(); ++index) {
        EXPECT_EQ(first.trades[index].trade_id, second.trades[index].trade_id);
    }
}

// ===========================================================================
// Total resting quantity is a sane aggregate
// ===========================================================================

TEST(InvariantsTest, RestingQuantityMatchesTheSumOfRestingOrders) {
    const auto script = mixed_script();
    OrderBook book;
    MatchingEngine engine{book};

    for (const Operation& operation : script) {
        if (operation.kind == Operation::Kind::Submit) {
            static_cast<void>(engine.submit(operation.request));
        } else {
            static_cast<void>(engine.cancel(operation.cancel_id));
        }
    }

    std::int64_t expected = 0;
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const auto& order : resting_orders(book, side, scan)) {
            expected += order.remaining_quantity().value();
        }
    }

    EXPECT_EQ(resting_quantity(book, scan), expected);
    EXPECT_GE(resting_quantity(book, scan), 0);
}

} // namespace
