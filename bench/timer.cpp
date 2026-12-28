#include "timer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <thread>

#if !defined(_M_X64)
#include <cpuid.h>
#endif

namespace ome::bench {

namespace {

constexpr unsigned int PowerManagementLeaf = 0x80000007;
constexpr unsigned int InvariantCounterBit = 1U << 8U;

constexpr std::size_t CalibrationRounds = 5;
constexpr std::chrono::milliseconds CalibrationInterval{100};

[[nodiscard]] unsigned int power_management_flags() noexcept {
#if defined(_M_X64)
    std::array<int, 4> registers{};
    __cpuid(registers.data(), static_cast<int>(PowerManagementLeaf));
    return static_cast<unsigned int>(std::get<3>(registers));
#else
    unsigned int eax = 0;
    unsigned int ebx = 0;
    unsigned int ecx = 0;
    unsigned int edx = 0;
    __get_cpuid(PowerManagementLeaf, &eax, &ebx, &ecx, &edx);
    return edx;
#endif
}

[[nodiscard]] double measure_nanoseconds_per_tick() noexcept {
    using Clock = std::chrono::steady_clock;

    const auto clock_start = Clock::now();
    const Ticks ticks_start = start_ticks();
    std::this_thread::sleep_for(CalibrationInterval);
    const auto clock_stop = Clock::now();
    const Ticks ticks_stop = start_ticks();

    const std::chrono::duration<double, std::nano> elapsed = clock_stop - clock_start;
    return elapsed.count() / static_cast<double>(ticks_stop - ticks_start);
}

} // namespace

bool has_invariant_counter() noexcept {
    return (power_management_flags() & InvariantCounterBit) != 0;
}

TickScale TickScale::calibrate() noexcept {
    std::array<double, CalibrationRounds> rounds{};
    std::ranges::generate(rounds, measure_nanoseconds_per_tick);
    std::ranges::sort(rounds);
    return TickScale{std::get<CalibrationRounds / 2>(rounds)};
}

} // namespace ome::bench
