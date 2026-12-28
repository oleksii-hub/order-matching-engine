#include <paced_timer.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace {

using namespace ome::bench;

struct FakeClock {
    static inline Ticks now = 0;

    static Ticks start() noexcept {
        return now++;
    }

    static Ticks stop() noexcept {
        return now;
    }
};

class PacedTimerTest : public ::testing::Test {
protected:
    void SetUp() override {
        FakeClock::now = 0;
    }

    static std::vector<Latency> time_calls(const std::vector<Ticks>& durations, Ticks interval) {
        PacedTimer<FakeClock> timer{Schedule{.first_due = interval, .interval = interval}};
        std::vector<Latency> latencies;
        for (const Ticks duration : durations) {
            const auto call = [duration]() noexcept { return FakeClock::now += duration; };
            latencies.push_back(timer.time_next(call).latency);
        }
        return latencies;
    }
};

TEST_F(PacedTimerTest, ACallThatStartsOnTimeHasEqualServiceAndResponseTime) {
    const std::vector<Latency> latencies = time_calls({4, 4, 4}, 100);

    for (const Latency& latency : latencies) {
        EXPECT_EQ(latency, (Latency{.service = 5, .response = 5}));
    }
}

TEST_F(PacedTimerTest, AStallIsChargedToEveryCallItDelays) {
    const std::vector<Latency> latencies = time_calls({249, 9, 9, 9, 9}, 100);

    const std::vector<Latency> expected{
        {.service = 250, .response = 250}, {.service = 10, .response = 160},
        {.service = 10, .response = 70},   {.service = 10, .response = 10},
        {.service = 10, .response = 10},
    };
    EXPECT_EQ(latencies, expected);
}

TEST_F(PacedTimerTest, ACallNeverStartsBeforeItIsDue) {
    PacedTimer<FakeClock> timer{Schedule{.first_due = 50, .interval = 100}};

    const Ticks first = timer.time_next([]() noexcept { return FakeClock::now; }).result;
    const Ticks second = timer.time_next([]() noexcept { return FakeClock::now; }).result;

    EXPECT_GE(first, 50U);
    EXPECT_GE(second, 150U);
}

} // namespace
