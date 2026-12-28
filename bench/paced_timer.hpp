#pragma once

#include "ticks.hpp"

#include <concepts>
#include <utility>

namespace ome::bench {

template <typename T>
concept TickClock = requires {
    { T::start() } noexcept -> std::same_as<Ticks>;
    { T::stop() } noexcept -> std::same_as<Ticks>;
};

struct Schedule {
    Ticks first_due;
    Ticks interval;
};

struct Latency {
    Ticks service;
    Ticks response;

    friend bool operator==(const Latency&, const Latency&) = default;
};

template <typename Result> struct Timed {
    Latency latency;
    Result result;
};

// Issues calls on a fixed schedule. Response time runs from when a call was due
// rather than from when it started, so a slow call is also charged to every call
// it delays.
template <TickClock Clock> class PacedTimer {
public:
    explicit PacedTimer(const Schedule& schedule) noexcept
        : due_(schedule.first_due), interval_(schedule.interval) {}

    template <typename Call> [[nodiscard]] auto time_next(Call call) noexcept {
        const Ticks due = std::exchange(due_, due_ + interval_);

        Ticks started = Clock::start();
        while (started < due) {
            started = Clock::start();
        }
        auto result = call();
        const Ticks stopped = Clock::stop();

        return Timed<decltype(result)>{
            .latency = Latency{.service = stopped - started, .response = stopped - due},
            .result = std::move(result)};
    }

private:
    Ticks due_;
    Ticks interval_;
};

} // namespace ome::bench
