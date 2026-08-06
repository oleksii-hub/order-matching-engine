#include <support/book_view.hpp>
#include <support/reference_model.hpp>
#include <support/script.hpp>

#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// The engine against an independently written one. This is the only test in the
// suite that can catch a matcher which is wrong the same way every time --
// invariants, conservation and determinism all hold for a consistently wrong
// engine, as the maker-price mutation demonstrates.
namespace {

using namespace ome;
using namespace ome::test_support;

::testing::AssertionResult reasons_match(OrderError actual, OrderError expected,
                                         const char* what, std::size_t index) {
    if (actual == expected) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << what << " " << index << ": rejection reason "
                                         << static_cast<int>(actual) << " vs "
                                         << static_cast<int>(expected);
}

// Runs a script against both in lockstep, comparing every operation's outcome
// and then the resulting book.
::testing::AssertionResult agrees_with_model(const std::vector<Operation>& script) {
    MatchingEngine engine;
    ReferenceModel model;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const Operation& operation = script[index];

        if (operation.kind == Operation::Kind::Submit) {
            const auto actual = engine.submit(operation.request);
            const auto expected = model.submit(operation.request);

            if (actual.has_value() != expected.has_value()) {
                return ::testing::AssertionFailure()
                       << "submit " << index << " (id " << operation.request.id << "): engine "
                       << (actual ? "accepted" : "rejected") << ", model "
                       << (expected ? "accepted" : "rejected");
            }
            if (!actual) {
                if (const auto r = reasons_match(actual.error(), expected.error(), "submit", index);
                    !r) {
                    return r;
                }
                continue;
            }
            if (const auto r = trades_match(*actual, *expected); !r) {
                return ::testing::AssertionFailure() << "submit " << index << ": " << r.message();
            }
        } else {
            const auto actual = engine.cancel(operation.cancel_id);
            const auto expected = model.cancel(operation.cancel_id);

            if (actual.has_value() != expected.has_value()) {
                return ::testing::AssertionFailure()
                       << "cancel " << index << " (id " << operation.cancel_id.value()
                       << "): engine " << (actual ? "accepted" : "rejected") << ", model "
                       << (expected ? "accepted" : "rejected");
            }
            if (!actual) {
                if (const auto r = reasons_match(actual.error(), expected.error(), "cancel", index);
                    !r) {
                    return r;
                }
            } else if (*actual != *expected) {
                return ::testing::AssertionFailure()
                       << "cancel " << index << ": removed " << actual->value() << ", model "
                       << expected->value();
            }
        }
    }

    if (const auto r = orders_match(resting_orders(engine.book(), Side::Buy),
                                    model.resting_orders(Side::Buy), "final bids");
        !r) {
        return r;
    }
    return orders_match(resting_orders(engine.book(), Side::Sell),
                        model.resting_orders(Side::Sell), "final asks");
}

TEST(DifferentialTest, MixedScript) {
    EXPECT_TRUE(agrees_with_model(mixed_script()));
}

TEST(DifferentialTest, RandomScripts) {
    for (std::uint32_t seed = 1; seed <= 50; ++seed) {
        EXPECT_TRUE(agrees_with_model(random_script(seed, 150))) << "seed " << seed;
    }
}

// Long runs reach states short ones do not: deep books, levels emptied and
// repopulated, orders surviving many partial fills.
TEST(DifferentialTest, LongRandomScripts) {
    for (std::uint32_t seed = 500; seed <= 505; ++seed) {
        EXPECT_TRUE(agrees_with_model(random_script(seed, 1000))) << "seed " << seed;
    }
}

} // namespace
