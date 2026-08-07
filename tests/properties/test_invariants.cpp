#include <support/script.hpp>

#include <gtest/gtest.h>

#include <cstdint>

// What must hold after every operation, whatever the operation was. The
// scenario suites check specific behaviours; these check the properties no
// individual scenario owns.
namespace {

using namespace ome;
using namespace ome::test_support;

TEST(InvariantsTest, MixedScriptNeverViolatesThem) {
    const RunResult result = run(mixed_script());

    EXPECT_TRUE(result.invariants);
    ASSERT_FALSE(result.trades.empty()) << "the script must actually exercise matching";
}

TEST(InvariantsTest, RandomScriptsNeverViolateThem) {
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        const RunResult result = run(random_script(seed, 150));

        EXPECT_TRUE(result.invariants) << "seed " << seed;
        EXPECT_FALSE(result.trades.empty()) << "seed " << seed << " never matched";
    }
}

TEST(InvariantsTest, LongRandomScriptsNeverViolateThem) {
    for (std::uint32_t seed = 500; seed <= 505; ++seed) {
        EXPECT_TRUE(run(random_script(seed, 1000)).invariants) << "seed " << seed;
    }
}

TEST(InvariantsTest, RejectedOperationsChangeNothing) {
    EXPECT_TRUE(run(mixed_script()).rejections_are_inert);

    for (std::uint32_t seed = 200; seed <= 220; ++seed) {
        EXPECT_TRUE(run(random_script(seed, 150)).rejections_are_inert) << "seed " << seed;
    }
}

// Queues stay in arrival order. This is checked inside run() after every
// operation, along with the rest -- the engine cannot produce an out-of-order
// level through its public interface, so the two tests below verify the
// detector instead: that it accepts a real book, and that it would reject one.
TEST(InvariantsTest, ArrivalOrderIsAcceptedWhenItHolds) {
    OrderBook book;
    ArrivalLog arrivals;

    for (std::uint64_t id = 1; id <= 3; ++id) {
        book.add(Order{OrderId{id}, Side::Buy, Price{50}, Quantity{10}});
        arrivals.record(OrderId{id});
    }

    EXPECT_TRUE(arrivals.fifo_holds(book));
}

// A detector that cannot fail is indistinguishable from no detector, so this
// feeds it a queue whose arrival numbers run backwards.
TEST(InvariantsTest, ArrivalOrderIsRejectedWhenItDoesNot) {
    OrderBook book;
    ArrivalLog arrivals;

    // Recorded back to front, so the queue the book holds disagrees with the
    // order the log says they arrived in.
    arrivals.record(OrderId{2});
    arrivals.record(OrderId{1});
    book.add(Order{OrderId{1}, Side::Buy, Price{50}, Quantity{10}});
    book.add(Order{OrderId{2}, Side::Buy, Price{50}, Quantity{10}});

    EXPECT_FALSE(arrivals.fifo_holds(book));
}

// Per submission, at the operation that produced it: executed plus remaining
// accounts for exactly what was submitted. Checked inside run(), because an
// aggregate taken once at the end can be satisfied by two errors cancelling.
TEST(InvariantsTest, EverySubmissionConservesItsQuantity) {
    EXPECT_TRUE(run(mixed_script()).conservation);

    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        EXPECT_TRUE(run(random_script(seed, 150)).conservation) << "seed " << seed;
    }
}

// The same law over a whole run, which also accounts for what cancels withdrew.
// Every accepted unit is executed (counted once per side, hence the doubling),
// still resting, or cancelled.
TEST(InvariantsTest, QuantityIsConservedAcrossAWholeRun) {
    const RunResult result = run(mixed_script());

    EXPECT_EQ(result.submitted_quantity,
              2 * result.traded_quantity + result.cancelled_quantity + total_resting(result));
}

TEST(InvariantsTest, QuantityIsConservedAcrossRandomScripts) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        const RunResult result = run(random_script(seed, 150));

        EXPECT_EQ(result.submitted_quantity,
                  2 * result.traded_quantity + result.cancelled_quantity + total_resting(result))
            << "seed " << seed;
    }
}

TEST(InvariantsTest, NoRestingOrderExceedsItsOriginalQuantity) {
    const RunResult result = run(mixed_script());

    for (const auto& order : result.bids) {
        EXPECT_LE(order.remaining_quantity(), order.original_quantity()) << describe(order);
    }
    for (const auto& order : result.asks) {
        EXPECT_LE(order.remaining_quantity(), order.original_quantity()) << describe(order);
    }
}

} // namespace
