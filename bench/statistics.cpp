#include "statistics.hpp"

#include <diagnostics/assert.hpp>

#include <algorithm>
#include <cstddef>

namespace ome::bench {

namespace {

[[nodiscard]] std::uint64_t nearest_rank(const std::vector<std::uint64_t>& sorted,
                                         std::size_t per_mille) noexcept {
    const std::size_t rank = ((sorted.size() * per_mille) + 999) / 1000;
    return sorted.at(rank - 1);
}

} // namespace

SampleSummary summarize(std::vector<std::uint64_t> samples) noexcept {
    OME_ASSERT_MSG(!samples.empty(), "a summary needs at least one sample");

    std::ranges::sort(samples);
    return SampleSummary{.min = samples.front(),
                         .p50 = nearest_rank(samples, 500),
                         .p99 = nearest_rank(samples, 990),
                         .p99_9 = nearest_rank(samples, 999),
                         .max = samples.back()};
}

} // namespace ome::bench
