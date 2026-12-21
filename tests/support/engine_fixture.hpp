#pragma once

#include <support/book_view.hpp>
#include <support/describe.hpp>
#include <support/requests.hpp>

#include <api/engine_config.hpp>
#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <api/order_snapshot.hpp>
#include <api/replace_request.hpp>
#include <api/replace_result.hpp>
#include <api/submit_result.hpp>
#include <book/order_book.hpp>
#include <core/quantity.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

namespace ome::test_support {

// Checks the reason without dereferencing an accepted result: calling .error()
// on a value-holding expected is undefined, so a regression here has to fail
// the test rather than crash it.
template <typename T>
[[nodiscard]] ::testing::AssertionResult rejected_with(const std::expected<T, OrderError>& result,
                                                       OrderError expected) {
    if (result.has_value()) {
        return ::testing::AssertionFailure()
               << "expected rejection " << name_of(expected) << ", but it was accepted";
    }
    if (result.error() != expected) {
        return ::testing::AssertionFailure()
               << "rejected with " << name_of(result.error()) << ", expected " << name_of(expected);
    }
    return ::testing::AssertionSuccess();
}

// One expected trade, seen from the taker: who it hit, at what price, how much.
struct Fill {
    std::uint64_t maker;
    std::int64_t price;
    std::int64_t quantity;
};

// The whole of an accepted submission's answer. Defaults describe nothing
// resting, nothing killed and no trades, so a scenario names only what it
// expects to be non-zero -- and everything it does not name is still checked.
struct SubmitExpectation {
    SubmitOutcome outcome;
    std::vector<Fill> fills{};
    std::int64_t resting = 0;
    std::int64_t killed = 0;
    std::optional<KillReason> kill_reason{};
};

struct ReplaceExpectation {
    std::int64_t cancelled;
    bool priority_retained;
    SubmitExpectation replacement;
};

[[nodiscard]] inline ::testing::AssertionResult result_matches(const SubmitResult& actual,
                                                               std::uint64_t taker, Side taker_side,
                                                               const SubmitExpectation& expected) {
    auto failure = [&] {
        return ::testing::AssertionFailure() << "got " << describe(actual) << ": ";
    };

    if (actual.outcome() != expected.outcome) {
        return failure() << "outcome is " << name_of(actual.outcome()) << ", expected "
                         << name_of(expected.outcome);
    }
    if (actual.resting_quantity().value() != expected.resting) {
        return failure() << "resting " << actual.resting_quantity().value() << ", expected "
                         << expected.resting;
    }
    if (actual.killed_quantity().value() != expected.killed) {
        return failure() << "killed " << actual.killed_quantity().value() << ", expected "
                         << expected.killed;
    }
    if (actual.kill_reason() != expected.kill_reason) {
        return failure() << "kill reason differs from "
                         << (expected.kill_reason ? name_of(*expected.kill_reason) : "none");
    }

    const auto& trades = actual.trades();
    if (trades.size() != expected.fills.size()) {
        return failure() << trades.size() << " trades, expected " << expected.fills.size();
    }

    for (std::size_t i = 0; i < trades.size(); ++i) {
        const Trade& trade = trades[i];
        const Fill& fill = expected.fills[i];
        if (trade.maker_order_id != OrderId{fill.maker} || trade.taker_order_id != OrderId{taker} ||
            trade.aggressor_side != taker_side || trade.price != Price{fill.price} ||
            trade.quantity != Quantity{fill.quantity}) {
            return failure() << "trade " << i << " is " << describe(trade) << ", expected maker "
                             << fill.maker << " taker " << taker << " aggressor "
                             << name_of(taker_side) << " price " << fill.price << " qty "
                             << fill.quantity;
        }
        if (i > 0 && trades[i - 1].trade_id.value() >= trade.trade_id.value()) {
            return failure() << "trade ids do not increase at " << i;
        }
    }

    return ::testing::AssertionSuccess();
}

[[nodiscard]] inline ::testing::AssertionResult
accepted_as(const std::expected<SubmitResult, OrderError>& result, const OrderRequest& request,
            const SubmitExpectation& expected) {
    if (!result) {
        return ::testing::AssertionFailure()
               << describe(request) << " was rejected with " << name_of(result.error());
    }
    return result_matches(*result, request.id, request.side, expected);
}

[[nodiscard]] inline ::testing::AssertionResult
replaced_as(const std::expected<ReplaceResult, OrderError>& result, const ReplaceRequest& request,
            const ReplaceExpectation& expected) {
    if (!result) {
        return ::testing::AssertionFailure()
               << describe(request) << " was rejected with " << name_of(result.error());
    }
    if (result->cancelled_quantity().value() != expected.cancelled) {
        return ::testing::AssertionFailure() << "cancelled " << result->cancelled_quantity().value()
                                             << ", expected " << expected.cancelled;
    }
    if (result->priority_retained() != expected.priority_retained) {
        return ::testing::AssertionFailure()
               << "priority " << (result->priority_retained() ? "retained" : "lost")
               << ", expected it " << (expected.priority_retained ? "retained" : "lost");
    }
    return result_matches(result->replacement(), request.replacement.id, request.replacement.side,
                          expected.replacement);
}

inline std::vector<OrderId> ids(std::initializer_list<std::uint64_t> raw) {
    std::vector<OrderId> result;
    for (const std::uint64_t id : raw) {
        result.emplace_back(id);
    }
    return result;
}

// The helpers every matching scenario uses, over an engine owned elsewhere.
//
// Every helper that establishes a precondition returns an AssertionResult and
// is [[nodiscard]], so the compiler insists the caller act on it: an ASSERT_*
// inside a helper returns from the *helper*, leaving the test to run on a
// precondition that was never established.
class EngineDriver {
protected:
    explicit EngineDriver(MatchingEngine& driven) noexcept : engine(driven) {}

    // An order that must rest untouched, checked on every result field.
    [[nodiscard]] ::testing::AssertionResult rest(const OrderRequest& request) {
        return accepted_as(engine.submit(request), request,
                           {.outcome = SubmitOutcome::Rested, .resting = request.quantity});
    }

    // The v1 shape: a limit order with the caller-facing default time in force.
    [[nodiscard]] ::testing::AssertionResult rest(std::uint64_t id, Side side, std::int64_t price,
                                                  std::int64_t quantity) {
        return rest(OrderRequest{id, side, price, quantity});
    }

    // An order expected to be accepted; hands back the whole result so a caller
    // can look at the trades, the outcome, or the remainder.
    SubmitResult submit(const OrderRequest& request) {
        auto result = engine.submit(request);
        if (!result) {
            ADD_FAILURE() << describe(request) << " was rejected: " << name_of(result.error());
            // SubmitResult has no empty state; a tradeless kill is the inert
            // stand-in, and the test has already failed.
            return SubmitResult::killed({}, KillReason::TimeInForce, Quantity{1});
        }
        return std::move(*result);
    }

    SubmitResult submit(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
        return submit(OrderRequest{id, side, price, quantity});
    }

    // Probes whether an id has been spent without changing anything: a zero
    // quantity is rejected either way, and a spent id outranks that fault.
    [[nodiscard]] ::testing::AssertionResult is_spent(std::uint64_t id) {
        const auto probe = engine.submit(OrderRequest{id, Side::Buy, 1, 0});
        if (probe) {
            return ::testing::AssertionFailure() << "the probe for id " << id << " was accepted";
        }
        if (probe.error() == OrderError::InvalidQuantity) {
            return ::testing::AssertionFailure() << "id " << id << " is not spent";
        }
        return rejected_with(probe, OrderError::DuplicateId);
    }

    [[nodiscard]] bool is_live(std::uint64_t id) const {
        return book().find(OrderId{id}).has_value();
    }

    [[nodiscard]] std::optional<OrderSnapshot> live(std::uint64_t id) const {
        return book().find(OrderId{id});
    }

    [[nodiscard]] std::optional<std::int64_t> remaining_of(std::uint64_t id) const {
        return live(id).transform(
            [](const OrderSnapshot& order) { return order.remaining_quantity.value(); });
    }

    [[nodiscard]] std::optional<std::int64_t> original_of(std::uint64_t id) const {
        return live(id).transform(
            [](const OrderSnapshot& order) { return order.original_quantity.value(); });
    }

    [[nodiscard]] std::vector<OrderId> queue(Side side, std::int64_t price) const {
        return queue_at(book(), side, price);
    }

    [[nodiscard]] BookSnapshot snapshot() const {
        return snapshot_of(book());
    }

    [[nodiscard]] ::testing::AssertionResult unchanged_since(const BookSnapshot& before) const {
        return book_unchanged(book(), before);
    }

    [[nodiscard]] const OrderBook& book() const noexcept {
        return engine.book();
    }

    MatchingEngine& engine;
};

namespace detail {
struct OwnedEngine {
    OwnedEngine() noexcept = default;

    explicit OwnedEngine(const EngineConfig& config) noexcept : owned_engine(config) {}

    MatchingEngine owned_engine;
};
} // namespace detail

// A fresh engine per test. The engine is a base rather than a member so that
// it is constructed before the driver that refers to it.
class EngineTest : public ::testing::Test, private detail::OwnedEngine, protected EngineDriver {
protected:
    EngineTest() noexcept : EngineDriver(owned_engine) {}

    explicit EngineTest(const EngineConfig& config) noexcept
        : detail::OwnedEngine(config), EngineDriver(owned_engine) {}
};

} // namespace ome::test_support
