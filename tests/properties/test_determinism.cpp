#include <support/book_view.hpp>
#include <support/script.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

void expect_identical(const std::vector<Operation>& script, const char* label) {
    const RunResult first = run(script);
    const RunResult second = run(script);

    EXPECT_TRUE(trades_match(first.trades, second.trades)) << label;
    EXPECT_TRUE(orders_match(first.bids, second.bids, "bids")) << label;
    EXPECT_TRUE(orders_match(first.asks, second.asks, "asks")) << label;
}

TEST(DeterminismTest, MixedScriptReplaysIdentically) {
    expect_identical(mixed_script(), "mixed script");
}

TEST(DeterminismTest, RandomScriptsReplayIdentically) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        expect_identical(random_script(seed, 150), "random script");
    }
}

// Trade ids belong to the engine, not to some global counter: a fresh engine
// numbers from the start rather than continuing where the last one stopped.
TEST(DeterminismTest, AFreshEngineNumbersTradesFromOne) {
    const RunResult first = run(mixed_script());
    const RunResult second = run(mixed_script());

    ASSERT_FALSE(first.trades.empty());
    EXPECT_EQ(first.trades.front().trade_id, second.trades.front().trade_id);
    EXPECT_EQ(first.trades.front().trade_id, TradeId{1});
}

} // namespace
