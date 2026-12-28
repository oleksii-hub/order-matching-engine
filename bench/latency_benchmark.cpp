#include "order_flow.hpp"
#include "outcome_check.hpp"
#include "paced_timer.hpp"
#include "platform.hpp"
#include "statistics.hpp"
#include "timer.hpp"

#include <diagnostics/assert.hpp>
#include <inspection/book_inspection.hpp>
#include <matching/matching_engine.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace ome;
using namespace ome::bench;

constexpr unsigned int BenchmarkProcessor = 2;
constexpr double IntervalNanoseconds = 2'000.0;
constexpr std::size_t FullRuns = 10;

struct Options {
    bool quick = false;
    std::string csv_path;
};

struct MachineSetup {
    bool pinned;
    bool priority_raised;
};

struct BookSetup {
    std::string_view name;
    FlowConfig config;
};

constexpr std::array Books{
    BookSetup{.name = "shallow", .config = ShallowBook},
    BookSetup{.name = "deep", .config = DeepBook},
};

struct Metric {
    std::string_view name;
    Ticks Latency::* field;
};

constexpr std::array Metrics{
    Metric{.name = "service", .field = &Latency::service},
    Metric{.name = "response", .field = &Latency::response},
};

struct LevelCounts {
    std::size_t bids = 0;
    std::size_t asks = 0;
};

struct RunConditions {
    double busy_percent = 0.0;
    LevelCounts levels_before;
    LevelCounts levels_after;
};

struct RunResult {
    std::vector<Latency> latencies;
    RunConditions conditions;
    std::size_t unexpected_outcomes = 0;
};

struct Record {
    std::size_t run;
    std::string_view book;
    std::string_view metric;
    OperationKind kind;
    std::size_t samples;
    SampleSummary summary;
    RunConditions conditions;
};

[[nodiscard]] std::string_view name_of(OperationKind kind) noexcept {
    switch (kind) {
        case OperationKind::PassiveSubmit: return "submit, rests";
        case OperationKind::TakeOneMaker: return "submit, takes 1";
        case OperationKind::SweepTenMakers: return "submit, sweeps 10";
        case OperationKind::Cancel: return "cancel";
        case OperationKind::ReplaceInPlace: return "replace, keeps place";
        case OperationKind::ReplaceAndRequeue: return "replace, moves";
    }
    return "unknown";
}

[[nodiscard]] auto apply(MatchingEngine& engine, const OrderRequest& request) noexcept {
    return engine.submit(request);
}

[[nodiscard]] auto apply(MatchingEngine& engine, const CancelRequest& request) noexcept {
    return engine.cancel(request.order_id);
}

[[nodiscard]] auto apply(MatchingEngine& engine, const ReplaceRequest& request) noexcept {
    return engine.replace(request);
}

[[nodiscard]] LevelCounts count_levels(const OrderBook& book) {
    return LevelCounts{.bids = level_prices(book, Side::Buy).size(),
                       .asks = level_prices(book, Side::Sell).size()};
}

[[nodiscard]] double busy_percent(const std::vector<Latency>& latencies, Ticks interval) {
    double busy = 0.0;
    for (const Latency& latency : latencies) {
        busy += static_cast<double>(latency.service);
    }
    return 100.0 * busy / (static_cast<double>(latencies.size()) * static_cast<double>(interval));
}

[[nodiscard]] RunResult run_once(const OrderFlow& flow, Ticks interval) {
    MatchingEngine engine;
    RunResult run{.latencies = std::vector<Latency>(flow.measured.size())};
    const auto check = [&run](OperationKind kind, const auto& result) noexcept {
        run.unexpected_outcomes += is_expected(kind, result) ? 0U : 1U;
    };

    for (const Operation& operation : flow.warmup) {
        std::visit([&](const auto& request) { check(operation.kind, apply(engine, request)); },
                   operation.request);
    }
    run.conditions.levels_before = count_levels(engine.book());

    PacedTimer<CounterClock> timer{
        Schedule{.first_due = start_ticks() + interval, .interval = interval}};
    std::ranges::transform(flow.measured, run.latencies.begin(), [&](const Operation& operation) {
        return std::visit(
            [&](const auto request) {
                const auto timed =
                    timer.time_next([&]() noexcept { return apply(engine, request); });
                check(operation.kind, timed.result);
                return timed.latency;
            },
            operation.request);
    });
    run.conditions.levels_after = count_levels(engine.book());
    run.conditions.busy_percent = busy_percent(run.latencies, interval);

    return run;
}

[[nodiscard]] std::vector<Ticks> samples_of(const OrderFlow& flow, const RunResult& run,
                                            OperationKind kind, const Metric& metric) {
    std::vector<Ticks> samples;
    auto latency = run.latencies.begin();
    for (const Operation& operation : flow.measured) {
        if (operation.kind == kind) {
            samples.push_back((*latency).*metric.field);
        }
        ++latency;
    }
    return samples;
}

void append_records(std::vector<Record>& records, std::size_t run_number, std::string_view book,
                    const OrderFlow& flow, const RunResult& run) {
    for (const Metric& metric : Metrics) {
        for (const MixEntry& entry : OperationMix) {
            std::vector<Ticks> samples = samples_of(flow, run, entry.kind, metric);
            const std::size_t count = samples.size();
            records.push_back(Record{.run = run_number,
                                     .book = book,
                                     .metric = metric.name,
                                     .kind = entry.kind,
                                     .samples = count,
                                     .summary = summarize(std::move(samples)),
                                     .conditions = run.conditions});
        }
    }
}

[[nodiscard]] std::string across_runs(std::span<const Record> records,
                                      std::uint64_t SampleSummary::* statistic,
                                      const TickScale& scale) {
    std::vector<std::uint64_t> values;
    for (const Record& record : records) {
        values.push_back(record.summary.*statistic);
    }
    const SampleSummary spread = summarize(std::move(values));
    const double unit = scale.nanoseconds_per_tick();
    return std::format("{:.0f} ({:.0f}-{:.0f})", static_cast<double>(spread.p50) * unit,
                       static_cast<double>(spread.min) * unit,
                       static_cast<double>(spread.max) * unit);
}

void print_table(const std::vector<Record>& records, std::string_view book, const Metric& metric,
                 const TickScale& scale) {
    std::println("\n{} book, {} time in ns: median of all runs (lowest-highest)", book,
                 metric.name);
    std::println("{:<22}{:>20}{:>32}{:>32}{:>32}", "operation", "p50", "p99", "p99.9", "max");

    for (const MixEntry& entry : OperationMix) {
        std::vector<Record> rows;
        std::ranges::copy_if(records, std::back_inserter(rows), [&](const Record& record) {
            return record.book == book && record.metric == metric.name && record.kind == entry.kind;
        });
        std::println("{:<22}{:>20}{:>32}{:>32}{:>32}", name_of(entry.kind),
                     across_runs(rows, &SampleSummary::p50, scale),
                     across_runs(rows, &SampleSummary::p99, scale),
                     across_runs(rows, &SampleSummary::p99_9, scale),
                     across_runs(rows, &SampleSummary::max, scale));
    }
}

[[nodiscard]] bool write_csv(const std::string& path, const std::vector<Record>& records,
                             const TickScale& scale) {
    std::ofstream file{path};
    const auto in_nanoseconds = [&scale](Ticks ticks) noexcept {
        return static_cast<double>(ticks) * scale.nanoseconds_per_tick();
    };

    file << "run,book,time,operation,samples,min_ns,p50_ns,p99_ns,p99_9_ns,max_ns,"
            "busy_percent,bid_levels_before,ask_levels_before,bid_levels_after,ask_levels_after\n";
    for (const Record& record : records) {
        const SampleSummary& summary = record.summary;
        const RunConditions& conditions = record.conditions;
        file << std::format(
            "{},{},{},\"{}\",{},{:.0f},{:.0f},{:.0f},{:.0f},{:.0f},{:.1f},{},{},{},{}\n",
            record.run, record.book, record.metric, name_of(record.kind), record.samples,
            in_nanoseconds(summary.min), in_nanoseconds(summary.p50), in_nanoseconds(summary.p99),
            in_nanoseconds(summary.p99_9), in_nanoseconds(summary.max), conditions.busy_percent,
            conditions.levels_before.bids, conditions.levels_before.asks,
            conditions.levels_after.bids, conditions.levels_after.asks);
    }
    file.close();
    return !file.fail();
}

[[nodiscard]] std::optional<Options> parse_options(std::span<char*> arguments) {
    Options options;
    for (auto argument = arguments.begin(); argument != arguments.end(); ++argument) {
        const std::string_view text{*argument};
        if (text == "--quick") {
            options.quick = true;
        } else if (text == "--csv" && std::next(argument) != arguments.end()) {
            options.csv_path = *++argument;
        } else {
            return std::nullopt;
        }
    }
    return options;
}

[[nodiscard]] std::string compiler_name() {
#if defined(__clang__)
    return std::format("Clang {}", __clang_version__);
#elif defined(_MSC_VER)
    return std::format("MSVC {}", _MSC_FULL_VER);
#else
    return std::format("GCC {}", __VERSION__);
#endif
}

void print_setup(const Options& options, const MachineSetup& machine, std::size_t runs,
                 const TickScale& scale) {
    std::println("compiler: {}", compiler_name());
    std::println("assertions: {}", OME_ASSERTS_ENABLED != 0 ? "on" : "off");
    std::println("counter rate: {:.4f} ticks per ns", 1.0 / scale.nanoseconds_per_tick());
    std::println("pinned to processor {}: {}", BenchmarkProcessor, machine.pinned ? "yes" : "NO");
    std::println("raised priority: {}", machine.priority_raised ? "yes" : "NO");
    std::println("one operation every {:.0f} ns, runs: {}", IntervalNanoseconds, runs);
    if (options.quick) {
        std::println("QUICK RUN: checks that the benchmark works, the numbers mean nothing");
    }
}

} // namespace

int main(int argument_count, char** argument_values) {
    const std::span arguments{argument_values, static_cast<std::size_t>(argument_count)};
    const std::optional<Options> options = parse_options(arguments.subspan(1));
    if (!options) {
        std::println("usage: latency_benchmark [--quick] [--csv <file>]");
        return 1;
    }
    if (!has_invariant_counter() && !options->quick) {
        std::println("this processor's time-stamp counter does not tick at a constant rate");
        return 1;
    }

    const MachineSetup machine{.pinned = pin_current_thread(BenchmarkProcessor),
                               .priority_raised = raise_priority()};
    const TickScale scale = TickScale::calibrate();
    const auto interval =
        static_cast<Ticks>(std::llround(IntervalNanoseconds / scale.nanoseconds_per_tick()));
    const std::size_t runs = options->quick ? 1 : FullRuns;
    print_setup(*options, machine, runs, scale);

    std::vector<OrderFlow> flows;
    for (const BookSetup& book : Books) {
        FlowConfig config = book.config;
        if (options->quick) {
            config.warmup_blocks = 10;
            config.measured_blocks = 100;
        }
        std::println("{} book: {} live orders, at most {} levels per side, seed {}", book.name,
                     config.live_orders, config.levels_per_side, config.seed);
        flows.push_back(generate_flow(config));
    }

    std::vector<Record> records;
    for (std::size_t run_number = 1; run_number <= runs; ++run_number) {
        auto flow = flows.begin();
        for (const BookSetup& book : Books) {
            const RunResult run = run_once(*flow, interval);
            if (run.unexpected_outcomes != 0) {
                std::println("{} operations did not do what the flow says they do",
                             run.unexpected_outcomes);
                return 1;
            }
            const RunConditions& conditions = run.conditions;
            std::println("run {}, {} book: engine busy {:.0f}%, bid/ask levels {}/{} before, "
                         "{}/{} after",
                         run_number, book.name, conditions.busy_percent,
                         conditions.levels_before.bids, conditions.levels_before.asks,
                         conditions.levels_after.bids, conditions.levels_after.asks);
            append_records(records, run_number, book.name, *flow, run);
            ++flow;
        }
    }

    for (const BookSetup& book : Books) {
        for (const Metric& metric : Metrics) {
            print_table(records, book.name, metric, scale);
        }
    }

    if (!options->csv_path.empty() && !write_csv(options->csv_path, records, scale)) {
        std::println("could not write {}", options->csv_path);
        return 1;
    }
}
