#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>
#include <support/reference_model.hpp>
#include <support/script.hpp>

#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

// The engine against an independently written one. This is the only test in the
// suite that can catch a matcher which is wrong the same way every time --
// invariants, conservation and determinism all hold for a consistently wrong
// engine, as the maker-price mutation demonstrates.
namespace {

using namespace ome;
using namespace ome::test_support;

::testing::AssertionResult reasons_match(OrderError actual, OrderError expected, const char* what,
                                         std::size_t index) {
    if (actual == expected) {
        return ::testing::AssertionSuccess();
    }

    return ::testing::AssertionFailure()
           << what << " " << index << ": rejection reason " << static_cast<int>(actual) << " vs "
           << static_cast<int>(expected);
}

// Runs a script against both in lockstep. After every operation the outcome is
// compared and every book invariant is re-checked (spec 11 asks for both in one
// randomized test); at the end the two books must agree order-for-order.
::testing::AssertionResult agrees_with_model(const std::vector<Operation>& script) {
    MatchingEngine engine;
    ReferenceModel model;
    ArrivalLog arrivals;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const Operation& operation = script[index];

        if (const auto* request = std::get_if<OrderRequest>(&operation)) {
            const auto actual = engine.submit(*request);
            const auto expected = model.submit(*request);

            if (actual.has_value() != expected.has_value()) {
                return ::testing::AssertionFailure()
                       << "submit " << index << " (id " << request->id << "): engine "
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

            if (const auto r = trades_match(actual->trades, expected->trades); !r) {
                return ::testing::AssertionFailure() << "submit " << index << ": " << r.message();
            }

            // The whole result is the contract, so the remainder and outcome
            // are compared too: an engine with the right trades and the wrong
            // remainder would otherwise pass.
            if (actual->resting_quantity != expected->resting_quantity) {
                return ::testing::AssertionFailure()
                       << "submit " << index << ": rests " << actual->resting_quantity.value()
                       << ", model " << expected->resting_quantity.value();
            }

            if (actual->outcome() != expected->outcome()) {
                return ::testing::AssertionFailure()
                       << "submit " << index << ": outcome " << name_of(actual->outcome())
                       << ", model " << name_of(expected->outcome());
            }

            if (!actual->resting_quantity.is_zero()) {
                arrivals.record(OrderId{request->id});
            }
        } else {
            const auto id = std::get<CancelOp>(operation).id;
            const auto actual = engine.cancel(id);
            const auto expected = model.cancel(id);

            if (actual.has_value() != expected.has_value()) {
                return ::testing::AssertionFailure()
                       << "cancel " << index << " (id " << id << "): engine "
                       << (actual ? "accepted" : "rejected") << ", model "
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

        auto held = book_invariants_hold(engine.book());

        if (held) {
            held = arrivals.fifo_holds(engine.book());
        }

        if (!held) {
            return ::testing::AssertionFailure()
                   << "after operation " << index << ": " << held.message();
        }
    }

    if (const auto r = orders_match(resting_orders(engine.book(), Side::Buy),
                                    model.resting_orders(Side::Buy), "final bids");
        !r) {
        return r;
    }

    return orders_match(resting_orders(engine.book(), Side::Sell), model.resting_orders(Side::Sell),
                        "final asks");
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
