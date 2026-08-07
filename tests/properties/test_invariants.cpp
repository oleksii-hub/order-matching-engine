#include <support/script.hpp>

#include <gtest/gtest.h>

#include <cstdint>

// What must hold after every operation, whatever the operation was. The
// scenario suites check specific behaviours; these check the properties no
// individual scenario owns.
//
// run() computes every per-operation property in one pass -- invariants,
// conservation, rejection inertness -- so each script is replayed once and all
// of its verdicts are asserted together.
namespace {

using namespace ome;
using namespace ome::test_support;

void expect_all_properties(const RunResult& result, std::uint32_t seed) {
    EXPECT_TRUE(result.invariants) << "seed " << seed;
    EXPECT_TRUE(result.conservation) << "seed " << seed;
    EXPECT_TRUE(result.rejections_are_inert) << "seed " << seed;
}

TEST(InvariantsTest, TheMixedScriptHoldsEveryProperty) {
    const RunResult result = run(mixed_script());

    ASSERT_FALSE(result.trades.empty()) << "the script must actually exercise matching";
    EXPECT_TRUE(result.invariants);
    EXPECT_TRUE(result.conservation);
    EXPECT_TRUE(result.rejections_are_inert);
}

TEST(InvariantsTest, RandomScriptsHoldEveryProperty) {
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        const RunResult result = run(random_script(seed, 150));

        EXPECT_FALSE(result.trades.empty()) << "seed " << seed << " never matched";
        expect_all_properties(result, seed);
    }
}

// Long runs reach states short ones do not: deep books, levels emptied and
// repopulated, orders surviving many partial fills.
TEST(InvariantsTest, LongRandomScriptsHoldEveryProperty) {
    for (std::uint32_t seed = 500; seed <= 505; ++seed) {
        expect_all_properties(run(random_script(seed, 1000)), seed);
    }
}

// Queues stay in arrival order. This is checked inside run() after every
// operation -- the engine cannot produce an out-of-order level through its
// public interface, so the two tests below verify the detector instead: that
// it accepts a real book, and that it would reject a wrong one.
TEST(InvariantsTest, ArrivalOrderIsAcceptedWhenItHolds) {
    OrderBook book;
    ArrivalLog arrivals;

    for (std::uint64_t id = 1; id <= 3; ++id) {
        book.add(Order{OrderId{id}, Side::Buy, Price{50}, Quantity{10}});
        arrivals.record(OrderId{id});
    }

    EXPECT_TRUE(arrivals.fifo_holds(book));
}

// A detector that cannot fail is indistinguishable from no detector.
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

// Conservation over a whole run, which also accounts for what cancels
// withdrew. Every accepted unit is executed (counted once per side, hence the
// doubling), still resting, or cancelled.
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
