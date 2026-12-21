#include <support/book_view.hpp>
#include <support/properties.hpp>
#include <support/script.hpp>

#include <api/kill_reason.hpp>
#include <api/submit_result.hpp>
#include <book/order_book.hpp>
#include <core/order.hpp>
#include <core/order_type.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

// What must hold after every operation, whatever the operation was. The
// scenario suites check specific behaviours; these check the properties no
// individual scenario owns.
//
// run() checks every per-operation property in one pass, so each script is
// replayed once and all of its verdicts are asserted together.
namespace {

using namespace ome;
using namespace ome::test_support;

void expect_all_properties(const RunResult& result, const char* label) {
    EXPECT_TRUE(result.verdicts.book_invariants) << label;
    EXPECT_TRUE(result.verdicts.fifo) << label;
    EXPECT_TRUE(result.verdicts.conservation) << label;
    EXPECT_TRUE(result.verdicts.rejections_are_inert) << label;
    EXPECT_TRUE(result.verdicts.fok_is_atomic) << label;
    EXPECT_TRUE(result.verdicts.amend_priority) << label;
    EXPECT_TRUE(result.verdicts.resting_is_reported) << label;
}

std::int64_t total_resting(const BookSnapshot& book) {
    std::int64_t total = 0;
    for (const auto* side : {&book.bids, &book.asks}) {
        for (const Order& order : *side) {
            total += order.remaining_quantity().value();
        }
    }
    return total;
}

// Every accepted unit is executed (counted once per side of a trade, so each
// traded unit appears twice), still resting, killed, or cancelled.
::testing::AssertionResult conserved_over_the_run(const RunResult& result) {
    const auto& totals = result.totals;
    const std::int64_t accounted =
        totals.executed + totals.killed + totals.cancelled + total_resting(result.book);

    if (accounted == totals.accepted) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << "accepted " << totals.accepted << ", accounted for " << accounted << " (executed "
           << totals.executed << ", killed " << totals.killed << ", cancelled " << totals.cancelled
           << ", resting " << total_resting(result.book) << ")";
}

TEST(InvariantsTest, TheMixedScriptHoldsEveryProperty) {
    const RunResult result = run(mixed_script());

    ASSERT_FALSE(result.trades.empty()) << "the script must actually exercise matching";
    expect_all_properties(result, "mixed script");
}

TEST(InvariantsTest, TheLifecycleScriptHoldsEveryProperty) {
    const RunResult result = run(lifecycle_script());

    ASSERT_FALSE(result.trades.empty()) << "the script must actually exercise matching";
    expect_all_properties(result, "lifecycle script");
}

TEST(InvariantsTest, RandomScriptsHoldEveryProperty) {
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        const RunResult result = run(random_script(seed, 200));

        EXPECT_FALSE(result.trades.empty()) << "seed " << seed << " never matched";
        expect_all_properties(result, ("seed " + std::to_string(seed)).c_str());
    }
}

// Long runs reach states short ones do not: deep books, levels emptied and
// repopulated, orders surviving many partial fills and several amendments.
TEST(InvariantsTest, LongRandomScriptsHoldEveryProperty) {
    for (std::uint32_t seed = 500; seed <= 505; ++seed) {
        expect_all_properties(run(random_script(seed, 1500)),
                              ("seed " + std::to_string(seed)).c_str());
    }
}

// The generator is only useful if it reaches the behaviours it exists for, and
// reaches them often. A change that quietly made, say, priority-keeping amends
// rare would leave every property test green while testing much less, so each
// behaviour must turn up in at least one operation in a hundred.
TEST(InvariantsTest, RandomScriptsExerciseEveryV2BehaviourOften) {
    struct Seen {
        std::size_t ioc_kills = 0;
        std::size_t unfillable_foks = 0;
        std::size_t filled_foks = 0;
        std::size_t market_fills = 0;
        std::size_t retained_replaces = 0;
        std::size_t lost_replaces = 0;
        std::size_t crossing_replaces = 0;
        std::size_t replaces_of_partially_executed = 0;
        std::size_t replace_rejections = 0;
    } seen;

    constexpr std::uint32_t seeds = 40;
    constexpr std::size_t length = 200;

    for (std::uint32_t seed = 1; seed <= seeds; ++seed) {
        const auto script = random_script(seed, length);
        const RunResult result = run(script);
        std::unordered_map<std::uint64_t, std::int64_t> original_quantity;

        for (std::size_t i = 0; i < script.size(); ++i) {
            if (const auto* submitted = std::get_if<SubmitOutcomeOrError>(&result.results[i]);
                submitted && *submitted) {
                const auto& request = std::get<OrderRequest>(script[i]);
                const SubmitResult& answer = **submitted;
                original_quantity[request.id] = request.quantity;

                seen.ioc_kills += answer.kill_reason() == KillReason::TimeInForce ? 1u : 0u;
                seen.unfillable_foks += answer.kill_reason() == KillReason::Unfillable ? 1u : 0u;
                seen.filled_foks +=
                    request.time_in_force == Fok && answer.outcome() == SubmitOutcome::FullyFilled
                        ? 1u
                        : 0u;
                seen.market_fills +=
                    request.type == OrderType::Market && !answer.trades().empty() ? 1u : 0u;
            }

            const auto* replaced = std::get_if<ReplaceOutcomeOrError>(&result.results[i]);
            if (replaced == nullptr) {
                continue;
            }
            if (!*replaced) {
                ++seen.replace_rejections;
                continue;
            }

            const auto& request = std::get<ReplaceOp>(script[i]).request;
            const SubmitResult& replacement = (*replaced)->replacement();
            std::int64_t leaves =
                replacement.resting_quantity().value() + replacement.killed_quantity().value();
            for (const auto& trade : replacement.trades()) {
                leaves += trade.quantity.value();
            }
            seen.replaces_of_partially_executed +=
                (*replaced)->cancelled_quantity().value() < original_quantity[request.original_id]
                    ? 1u
                    : 0u;
            original_quantity[request.replacement.id] = leaves;

            if ((*replaced)->priority_retained()) {
                ++seen.retained_replaces;
            } else {
                ++seen.lost_replaces;
                seen.crossing_replaces += replacement.trades().empty() ? 0u : 1u;
            }
        }
    }

    const std::size_t often = seeds * length / 100;
    EXPECT_GE(seen.ioc_kills, often);
    EXPECT_GE(seen.unfillable_foks, often);
    EXPECT_GE(seen.filled_foks, often);
    EXPECT_GE(seen.market_fills, often);
    EXPECT_GE(seen.retained_replaces, often);
    EXPECT_GE(seen.lost_replaces, often);
    EXPECT_GE(seen.crossing_replaces, often);
    EXPECT_GE(seen.replaces_of_partially_executed, often);
    EXPECT_GE(seen.replace_rejections, often);
}

// Queues stay in arrival order. This is checked inside run() after every
// operation -- the engine cannot produce an out-of-order level through its
// public interface, so the two tests below verify the detector instead: that
// it accepts a real book, and that it would reject a wrong one.
TEST(InvariantsTest, ArrivalOrderIsAcceptedWhenItHolds) {
    OrderBook book;
    ArrivalLog arrivals;

    for (std::uint64_t id = 1; id <= 3; ++id) {
        book.add(Order{OrderId{id}, Side::Buy, Price{50}, Quantity{10}});
        arrivals.record(OrderId{id});
    }

    EXPECT_TRUE(arrivals.fifo_holds(book));
}

// A detector that cannot fail is indistinguishable from no detector.
TEST(InvariantsTest, ArrivalOrderIsRejectedWhenItDoesNot) {
    OrderBook book;
    ArrivalLog arrivals;

    // Recorded back to front, so the queue the book holds disagrees with the
    // order the log says they arrived in.
    arrivals.record(OrderId{2});
    arrivals.record(OrderId{1});
    book.add(Order{OrderId{1}, Side::Buy, Price{50}, Quantity{10}});
    book.add(Order{OrderId{2}, Side::Buy, Price{50}, Quantity{10}});

    EXPECT_FALSE(arrivals.fifo_holds(book));
}

// The same for the per-id ledger: an order whose reported quantities do not
// add up must be caught.
TEST(InvariantsTest, AQuantityThatIsNotAccountedForIsCaught) {
    OrderBook book;
    Ledger ledger;

    ledger.on_submit(OrderRequest{1, Side::Buy, 50, 10}, SubmitResult::rested(Quantity{10}));
    book.add(Order{OrderId{1}, Side::Buy, Price{50}, Quantity{9}});

    EXPECT_FALSE(ledger.conserved(book));
}

// And an id accepted twice must not quietly replace the first order's history.
TEST(InvariantsTest, AnIdAcceptedTwiceIsCaught) {
    OrderBook book;
    Ledger ledger;

    ledger.on_submit(OrderRequest{1, Side::Buy, 50, 10},
                     SubmitResult::killed({}, KillReason::TimeInForce, Quantity{10}));
    ledger.on_submit(OrderRequest{1, Side::Buy, 50, 10},
                     SubmitResult::killed({}, KillReason::TimeInForce, Quantity{10}));

    EXPECT_FALSE(ledger.conserved(book));
}

TEST(InvariantsTest, QuantityIsConservedAcrossAWholeRun) {
    EXPECT_TRUE(conserved_over_the_run(run(mixed_script())));
    EXPECT_TRUE(conserved_over_the_run(run(lifecycle_script())));
}

TEST(InvariantsTest, QuantityIsConservedAcrossRandomScripts) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        EXPECT_TRUE(conserved_over_the_run(run(random_script(seed, 200)))) << "seed " << seed;
    }
}

} // namespace
