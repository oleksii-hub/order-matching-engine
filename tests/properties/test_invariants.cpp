#include <support/script.hpp>

#include <gtest/gtest.h>

#include <cstdint>

// Spec 8: what must hold after every operation, whatever the operation was.
// The scenario suites check specific behaviours; these check the properties no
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

// Spec 4.1 and 4.2: a rejected operation leaves the book exactly as it was.
TEST(InvariantsTest, RejectedOperationsChangeNothing) {
    EXPECT_TRUE(run(mixed_script()).rejections_are_inert);

    for (std::uint32_t seed = 200; seed <= 220; ++seed) {
        EXPECT_TRUE(run(random_script(seed, 150)).rejections_are_inert) << "seed " << seed;
    }
}

// Spec 8.5. Every unit accepted ends up in exactly one of three places:
// executed (counted once per side, hence the doubling), still resting, or
// withdrawn by a cancel.
TEST(InvariantsTest, QuantityIsConserved) {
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
