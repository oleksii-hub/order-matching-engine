#include <statistics.hpp>

#include <diagnostics/assert.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

namespace {

using namespace ome::bench;

std::vector<std::uint64_t> one_to(std::size_t count) {
    std::vector<std::uint64_t> samples(count);
    std::iota(samples.begin(), samples.end(), std::uint64_t{1});
    return samples;
}

TEST(StatisticsTest, AThousandSamplesPutEachPercentileOnItsOwnRank) {
    const SampleSummary expected{.min = 1, .p50 = 500, .p99 = 990, .p99_9 = 999, .max = 1000};

    EXPECT_EQ(summarize(one_to(1000)), expected);
}

TEST(StatisticsTest, AFractionalRankRoundsUp) {
    const SampleSummary expected{.min = 1, .p50 = 51, .p99 = 100, .p99_9 = 101, .max = 101};

    EXPECT_EQ(summarize(one_to(101)), expected);
}

TEST(StatisticsTest, AHundredSamplesAreTooFewToTellP99_9FromMax) {
    const SampleSummary expected{.min = 1, .p50 = 50, .p99 = 99, .p99_9 = 100, .max = 100};

    EXPECT_EQ(summarize(one_to(100)), expected);
}

TEST(StatisticsTest, APercentileIsAlwaysASampleNeverAnAverage) {
    EXPECT_EQ(summarize({10, 40}).p50, 10U);
}

TEST(StatisticsTest, ASingleSampleIsEveryStatistic) {
    const SampleSummary expected{.min = 7, .p50 = 7, .p99 = 7, .p99_9 = 7, .max = 7};

    EXPECT_EQ(summarize({7}), expected);
}

TEST(StatisticsTest, SampleOrderDoesNotMatter) {
    std::vector<std::uint64_t> reversed = one_to(1000);
    std::ranges::reverse(reversed);

    EXPECT_EQ(summarize(reversed), summarize(one_to(1000)));
}

TEST(StatisticsTest, OneSlowSampleInAThousandShowsOnlyInMax) {
    std::vector<std::uint64_t> samples(999, 20);
    samples.push_back(50'000);
    const SampleSummary expected{.min = 20, .p50 = 20, .p99 = 20, .p99_9 = 20, .max = 50'000};

    EXPECT_EQ(summarize(samples), expected);
}

#if OME_ASSERTS_ENABLED

TEST(StatisticsDeathTest, SummarizingNothingAborts) {
    EXPECT_DEATH(static_cast<void>(summarize({})), "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
