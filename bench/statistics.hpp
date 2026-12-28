#pragma once

#include <cstdint>
#include <vector>

namespace ome::bench {

struct SampleSummary {
    std::uint64_t min;
    std::uint64_t p50;
    std::uint64_t p99;
    std::uint64_t p99_9;
    std::uint64_t max;

    friend bool operator==(const SampleSummary&, const SampleSummary&) = default;
};

[[nodiscard]] SampleSummary summarize(std::vector<std::uint64_t> samples) noexcept;

} // namespace ome::bench
