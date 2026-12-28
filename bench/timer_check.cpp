#include "statistics.hpp"
#include "timer.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <print>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ome::bench;

constexpr std::size_t SampleCount = 1'000'000;

template <typename Measure> [[nodiscard]] std::vector<std::uint64_t> collect(Measure measure) {
    std::vector<std::uint64_t> samples(SampleCount);
    std::ranges::generate(samples, measure);
    return samples;
}

[[nodiscard]] std::uint64_t time_nothing_with_steady_clock() noexcept {
    const auto start = std::chrono::steady_clock::now();
    const auto stop = std::chrono::steady_clock::now();
    const std::chrono::nanoseconds elapsed = stop - start;
    return static_cast<std::uint64_t>(elapsed.count());
}

[[nodiscard]] std::uint64_t time_nothing_with_counter() noexcept {
    const Ticks start = start_ticks();
    const Ticks stop = stop_ticks();
    return stop - start;
}

[[nodiscard]] std::uint64_t smallest_step(const std::vector<std::uint64_t>& samples) noexcept {
    std::uint64_t step = 0;
    for (const std::uint64_t sample : samples) {
        step = std::gcd(step, sample);
    }
    return step;
}

void print_header() {
    std::println("{:<14}{:>10}{:>10}{:>10}{:>10}{:>10}{:>12}", "clock (ns)", "step", "min", "p50",
                 "p99", "p99.9", "max");
}

void print_row(std::string_view name, std::vector<std::uint64_t> samples,
               double nanoseconds_per_unit) {
    const std::uint64_t step = smallest_step(samples);
    const SampleSummary summary = summarize(std::move(samples));
    const auto to_nanoseconds = [nanoseconds_per_unit](std::uint64_t value) noexcept {
        return static_cast<double>(value) * nanoseconds_per_unit;
    };

    std::println("{:<14}{:>10.1f}{:>10.1f}{:>10.1f}{:>10.1f}{:>10.1f}{:>12.1f}", name,
                 to_nanoseconds(step), to_nanoseconds(summary.min), to_nanoseconds(summary.p50),
                 to_nanoseconds(summary.p99), to_nanoseconds(summary.p99_9),
                 to_nanoseconds(summary.max));
}

} // namespace

int main() {
    if (!has_invariant_counter()) {
        std::println("this processor's time-stamp counter does not tick at a constant rate");
        return 1;
    }

    const TickScale scale = TickScale::calibrate();
    std::println("counter rate: {:.4f} ticks per ns", 1.0 / scale.nanoseconds_per_tick());
    std::println("samples per clock: {}\n", SampleCount);

    print_header();
    print_row("steady_clock", collect(time_nothing_with_steady_clock), 1.0);
    print_row("counter", collect(time_nothing_with_counter), scale.nanoseconds_per_tick());
}
