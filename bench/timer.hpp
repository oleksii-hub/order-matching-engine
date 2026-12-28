#pragma once

#include "ticks.hpp"

#if defined(_M_X64)
#include <intrin.h>
#elif defined(__x86_64__)
#include <x86intrin.h>
#else
#error "the benchmark timer reads the x86-64 time-stamp counter"
#endif

namespace ome::bench {

[[nodiscard]] inline Ticks start_ticks() noexcept {
    _mm_lfence();
    const Ticks ticks = __rdtsc();
    _mm_lfence();
    return ticks;
}

[[nodiscard]] inline Ticks stop_ticks() noexcept {
    unsigned int processor_id = 0;
    const Ticks ticks = __rdtscp(&processor_id);
    _mm_lfence();
    return ticks;
}

struct CounterClock {
    [[nodiscard]] static Ticks start() noexcept {
        return start_ticks();
    }

    [[nodiscard]] static Ticks stop() noexcept {
        return stop_ticks();
    }
};

[[nodiscard]] bool has_invariant_counter() noexcept;

class TickScale {
public:
    [[nodiscard]] static TickScale calibrate() noexcept;

    [[nodiscard]] constexpr double nanoseconds_per_tick() const noexcept {
        return nanoseconds_per_tick_;
    }

private:
    explicit constexpr TickScale(double nanoseconds_per_tick) noexcept
        : nanoseconds_per_tick_(nanoseconds_per_tick) {}

    double nanoseconds_per_tick_;
};

} // namespace ome::bench
