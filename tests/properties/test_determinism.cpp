#include <support/book_view.hpp>
#include <support/properties.hpp>
#include <support/script.hpp>

#include <core/trade_id.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

// Two fresh engines fed the same script must give the same answer to every
// operation -- trades, outcomes, every reported quantity, every rejection --
// and leave the same book.
::testing::AssertionResult replays_identically(const std::vector<Operation>& script) {
    const RunResult first = run(script);
    const RunResult second = run(script);

    for (std::size_t i = 0; i < script.size(); ++i) {
        if (first.results[i] != second.results[i]) {
            return ::testing::AssertionFailure()
                   << "operation " << i << " (" << describe(script[i]) << ") answered differently";
        }
    }
    if (auto trades = trades_match(first.trades, second.trades); !trades) {
        return trades;
    }
    return snapshots_match(first.book, second.book);
}

TEST(DeterminismTest, MixedScriptReplaysIdentically) {
    EXPECT_TRUE(replays_identically(mixed_script()));
}

TEST(DeterminismTest, LifecycleScriptReplaysIdentically) {
    EXPECT_TRUE(replays_identically(lifecycle_script()));
}

TEST(DeterminismTest, RandomScriptsReplayIdentically) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        EXPECT_TRUE(replays_identically(random_script(seed, 200))) << "seed " << seed;
    }
}

// Trade ids belong to the engine, not to some global counter: a fresh engine
// numbers from the start rather than continuing where the last one stopped.
TEST(DeterminismTest, AFreshEngineNumbersTradesFromOne) {
    const RunResult first = run(lifecycle_script());
    const RunResult second = run(lifecycle_script());

    ASSERT_FALSE(first.trades.empty());
    EXPECT_EQ(first.trades.front().trade_id, second.trades.front().trade_id);
    EXPECT_EQ(first.trades.front().trade_id, TradeId{1});
}

} // namespace
