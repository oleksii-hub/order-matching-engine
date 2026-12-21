#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/describe.hpp>
#include <support/properties.hpp>
#include <support/reference_model.hpp>
#include <support/script.hpp>

#include <api/engine_config.hpp>
#include <api/order_error.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

// The engine against an independently written one. This is the only test in the
// suite that can catch a matcher which is wrong the same way every time --
// invariants, conservation and determinism all hold for a consistently wrong
// engine.
namespace {

using namespace ome;
using namespace ome::test_support;

OperationResult apply_to_model(ReferenceModel& model, const Operation& operation) {
    if (const auto* request = std::get_if<OrderRequest>(&operation)) {
        return model.submit(*request);
    }
    if (const auto* cancel = std::get_if<CancelOp>(&operation)) {
        return model.cancel(cancel->id);
    }
    return model.replace(std::get<ReplaceOp>(operation).request);
}

std::string describe_answer(const OperationResult& result) {
    return std::visit(
        [](const auto& outcome) -> std::string {
            if (!outcome) {
                return std::string{"rejected "} + name_of(outcome.error());
            }
            if constexpr (std::is_same_v<std::decay_t<decltype(*outcome)>, Quantity>) {
                return "cancelled " + std::to_string(outcome->value());
            } else {
                return describe(*outcome);
            }
        },
        result);
}

// The whole answer is the contract -- trades, outcome, resting, killed and
// cancelled quantities, kill reason, priority retention, or the rejection
// reason -- so results are compared whole rather than field by field.
::testing::AssertionResult same_answer(std::size_t index, const Operation& operation,
                                       const OperationResult& actual,
                                       const OperationResult& expected) {
    if (actual == expected) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << "operation " << index << " (" << describe(operation) << "):\n  engine "
           << describe_answer(actual) << "\n  model  " << describe_answer(expected);
}

::testing::AssertionResult same_book(const MatchingEngine& engine, const ReferenceModel& model) {
    if (auto bids = orders_match(resting_orders(engine.book(), Side::Buy),
                                 model.resting_orders(Side::Buy), "bids");
        !bids) {
        return bids;
    }
    return orders_match(resting_orders(engine.book(), Side::Sell), model.resting_orders(Side::Sell),
                        "asks");
}

struct Comparison {
    ::testing::AssertionResult agreed = ::testing::AssertionSuccess();
    std::size_t limit_rejections = 0;
};

// Runs a script against both in lockstep. After every operation the answers,
// the live-order counts and the two books order-for-order are compared, and
// every property is re-checked on the engine. The books are compared every
// time because a wrong resting order can leave the book again before the end
// without ever changing an answer.
Comparison compare_with_model(const std::vector<Operation>& script, const EngineConfig& config) {
    Comparison comparison;
    MatchingEngine engine{config};
    ReferenceModel model{config};
    PropertyChecker checker;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const Operation& operation = script[index];
        const BookSnapshot before = snapshot_of(engine.book());

        const OperationResult actual = apply(engine, operation);
        const OperationResult expected = apply_to_model(model, operation);

        if (auto same = same_answer(index, operation, actual, expected); !same) {
            comparison.agreed = same;
            return comparison;
        }

        if (engine.book().live_order_count() != model.live_order_count()) {
            comparison.agreed = ::testing::AssertionFailure()
                                << "after operation " << index << ": "
                                << engine.book().live_order_count() << " live orders, model "
                                << model.live_order_count();
            return comparison;
        }

        if (auto books = same_book(engine, model); !books) {
            comparison.agreed = ::testing::AssertionFailure()
                                << "after operation " << index << " (" << describe(operation)
                                << "): " << books.message();
            return comparison;
        }

        checker.observe(index, operation, actual, before, engine.book());
        if (auto held = checker.verdicts().all(); !held) {
            comparison.agreed = held;
            return comparison;
        }

        if (engine.book().live_order_count() > config.max_live_orders) {
            comparison.agreed = ::testing::AssertionFailure()
                                << "after operation " << index << ": "
                                << engine.book().live_order_count()
                                << " live orders exceed the bound " << config.max_live_orders;
            return comparison;
        }

        if (const auto* submitted = std::get_if<SubmitOutcomeOrError>(&actual);
            submitted != nullptr && !*submitted &&
            submitted->error() == OrderError::LiveOrdersLimitExceeded) {
            ++comparison.limit_rejections;
        }
    }

    return comparison;
}

::testing::AssertionResult agrees_with_model(const std::vector<Operation>& script) {
    return compare_with_model(script, EngineConfig{}).agreed;
}

TEST(DifferentialTest, MixedScript) {
    EXPECT_TRUE(agrees_with_model(mixed_script()));
}

TEST(DifferentialTest, LifecycleScript) {
    EXPECT_TRUE(agrees_with_model(lifecycle_script()));
}

TEST(DifferentialTest, RandomScripts) {
    for (std::uint32_t seed = 1; seed <= 50; ++seed) {
        EXPECT_TRUE(agrees_with_model(random_script(seed, 200))) << "seed " << seed;
    }
}

// Long runs reach states short ones do not: deep books, levels emptied and
// repopulated, orders surviving many partial fills and several amendments.
TEST(DifferentialTest, LongRandomScripts) {
    for (std::uint32_t seed = 500; seed <= 505; ++seed) {
        EXPECT_TRUE(agrees_with_model(random_script(seed, 1500))) << "seed " << seed;
    }
}

// A bound only a few orders deep keeps the random book pressed against it, so
// the engine and the model are compared on accepting and refusing at the limit
// with every property checked after every operation.
TEST(DifferentialTest, RandomScriptsAtTheLiveOrderLimit) {
    constexpr EngineConfig config{.max_live_orders = 6};
    std::size_t limit_rejections = 0;

    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        const Comparison comparison = compare_with_model(random_script(seed, 300), config);
        EXPECT_TRUE(comparison.agreed) << "seed " << seed;
        limit_rejections += comparison.limit_rejections;
    }

    EXPECT_GE(limit_rejections, 30u * 300u / 100u) << "the scripts rarely reached the limit";
}

} // namespace
