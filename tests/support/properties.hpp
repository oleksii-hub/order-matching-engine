#pragma once

#include <support/book_invariants.hpp>
#include <support/book_view.hpp>
#include <support/describe.hpp>
#include <support/script.hpp>

#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <api/replace_request.hpp>
#include <api/replace_result.hpp>
#include <api/submit_result.hpp>
#include <book/order_book.hpp>
#include <core/order.hpp>
#include <core/order_type.hpp>
#include <core/time_in_force.hpp>
#include <core/trade.hpp>
#include <inspection/book_inspection.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

// The per-operation properties every script must satisfy, and a runner that
// replays a script against a fresh engine while checking them.
namespace ome::test_support {

using SubmitOutcomeOrError = std::expected<SubmitResult, OrderError>;
using CancelOutcomeOrError = std::expected<Quantity, OrderError>;
using ReplaceOutcomeOrError = std::expected<ReplaceResult, OrderError>;

// What one operation answered. Every alternative compares with ==, so two runs
// can be compared result-for-result.
using OperationResult =
    std::variant<SubmitOutcomeOrError, CancelOutcomeOrError, ReplaceOutcomeOrError>;

inline OperationResult apply(MatchingEngine& engine, const Operation& operation) {
    if (const auto* request = std::get_if<OrderRequest>(&operation)) {
        return engine.submit(*request);
    }
    if (const auto* cancel = std::get_if<CancelOp>(&operation)) {
        return engine.cancel(cancel->id);
    }
    return engine.replace(std::get<ReplaceOp>(operation).request);
}

inline bool is_rejection(const OperationResult& result) {
    return std::visit([](const auto& outcome) { return !outcome.has_value(); }, result);
}

inline std::string describe(const Operation& operation) {
    if (const auto* request = std::get_if<OrderRequest>(&operation)) {
        return "submit " + describe(*request);
    }
    if (const auto* cancel = std::get_if<CancelOp>(&operation)) {
        return "cancel " + std::to_string(cancel->id);
    }
    return "replace " + describe(std::get<ReplaceOp>(operation).request);
}

// Arrival order is the one invariant the book cannot be asked about: a level
// hands back its orders in queue order, which is the very thing under test.
// The log remembers independently when each order joined its queue.
class ArrivalLog {
public:
    void record(OrderId id) {
        const auto [_, inserted] = sequence_.try_emplace(id, next_++);
        EXPECT_TRUE(inserted) << "order " << id.value() << " rested twice";
    }

    // A priority-keeping replace takes over its original's place in line.
    void inherit(OrderId original, OrderId replacement) {
        const auto it = sequence_.find(original);
        if (it == sequence_.end()) {
            ADD_FAILURE() << "replaced order " << original.value() << " never arrived";
            return;
        }
        sequence_.try_emplace(replacement, it->second);
    }

    // Within one price level, arrival numbers must only increase: matching
    // consumes from the front, new orders join the back, and a partial fill
    // moves nobody.
    [[nodiscard]] ::testing::AssertionResult fifo_holds(const OrderBook& book) const {
        for (const Side side : {Side::Buy, Side::Sell}) {
            for (const Price price : level_prices(book, side)) {
                std::optional<std::uint64_t> previous;

                for (const Order& order : orders_at(book, side, price)) {
                    const auto it = sequence_.find(order.id());

                    if (it == sequence_.end()) {
                        return ::testing::AssertionFailure()
                               << "resting order never recorded as arriving: " << describe(order);
                    }

                    if (previous && it->second <= *previous) {
                        return ::testing::AssertionFailure()
                               << "level " << price.ticks() << " is out of arrival order at "
                               << describe(order) << " (arrived " << it->second
                               << ", behind one that arrived " << *previous << ")";
                    }
                    previous = it->second;
                }
            }
        }
        return ::testing::AssertionSuccess();
    }

private:
    std::unordered_map<OrderId, std::uint64_t> sequence_;
    std::uint64_t next_{1};
};

// Per-id quantity accounting, built only from what results report. For every
// accepted order:
//
//   executed + resting + killed + cancelled = original quantity
//
// where a replacement's original quantity is its leaves quantity: the new
// total minus what its predecessor had already executed.
class Ledger {
public:
    struct Account {
        std::int64_t original = 0;
        std::int64_t executed = 0;
        std::int64_t killed = 0;
        std::int64_t cancelled = 0;
    };

    void on_submit(const OrderRequest& request, const SubmitResult& result) {
        open(request.id,
             Account{.original = request.quantity, .killed = result.killed_quantity().value()});
        on_trades(result.trades());
    }

    void on_cancel(std::uint64_t id, Quantity removed) {
        accounts_[id].cancelled += removed.value();
    }

    // Leaves is derived from the ledger's own executed count rather than from
    // the result, or the replacement's conservation would hold by definition.
    void on_replace(const ReplaceRequest& request, const ReplaceResult& result) {
        Account& original = accounts_[request.original_id];
        original.cancelled += result.cancelled_quantity().value();

        const std::int64_t leaves = request.replacement.quantity - original.executed;
        open(request.replacement.id,
             Account{.original = leaves, .killed = result.replacement().killed_quantity().value()});
        on_trades(result.replacement().trades());
    }

    [[nodiscard]] std::optional<std::int64_t> leaves_of(const ReplaceRequest& request) const {
        const auto it = accounts_.find(request.original_id);
        if (it == accounts_.end()) {
            return std::nullopt;
        }
        return request.replacement.quantity - it->second.executed;
    }

    [[nodiscard]] ::testing::AssertionResult conserved(const OrderBook& book) const {
        if (!reopened_) {
            return reopened_;
        }
        for (const auto& [id, account] : accounts_) {
            const auto live = book.find(OrderId{id});
            const std::int64_t resting = live ? live->remaining_quantity.value() : 0;
            const std::int64_t accounted =
                account.executed + resting + account.killed + account.cancelled;

            if (accounted != account.original) {
                return ::testing::AssertionFailure()
                       << "id " << id << ": executed " << account.executed << " + resting "
                       << resting << " + killed " << account.killed << " + cancelled "
                       << account.cancelled << " = " << accounted << ", original "
                       << account.original;
            }

            if (account.killed > 0 && live) {
                return ::testing::AssertionFailure()
                       << "id " << id << " had " << account.killed << " killed yet is live";
            }
        }
        return ::testing::AssertionSuccess();
    }

    struct Totals {
        std::int64_t accepted = 0;
        std::int64_t executed = 0;
        std::int64_t killed = 0;
        std::int64_t cancelled = 0;
    };

    // Executed is counted once per side of each trade, so every traded unit
    // appears twice.
    [[nodiscard]] Totals totals() const {
        Totals totals;
        for (const auto& [id, account] : accounts_) {
            totals.accepted += account.original;
            totals.executed += account.executed;
            totals.killed += account.killed;
            totals.cancelled += account.cancelled;
        }
        return totals;
    }

private:
    // An id is accepted once. Accepting it again would silently replace the
    // first order's history, so it is recorded as a failure instead.
    void open(std::uint64_t id, const Account& account) {
        if (const auto [_, inserted] = accounts_.try_emplace(id, account); !inserted && reopened_) {
            reopened_ = ::testing::AssertionFailure() << "id " << id << " was accepted twice";
        }
    }

    void on_trades(const std::vector<Trade>& trades) {
        for (const Trade& trade : trades) {
            for (const OrderId side_of_trade : {trade.maker_order_id, trade.taker_order_id}) {
                if (const auto it = accounts_.find(side_of_trade.value()); it != accounts_.end()) {
                    it->second.executed += trade.quantity.value();
                }
            }
        }
    }

    // Ordered, so a failure always names the same id first.
    std::map<std::uint64_t, Account> accounts_;
    ::testing::AssertionResult reopened_ = ::testing::AssertionSuccess();
};

// One verdict per property, each holding the first violation seen. Separate
// so a failure names the property that broke, not merely that one did.
struct Verdicts {
    ::testing::AssertionResult book_invariants = ::testing::AssertionSuccess();
    ::testing::AssertionResult fifo = ::testing::AssertionSuccess();
    ::testing::AssertionResult conservation = ::testing::AssertionSuccess();
    ::testing::AssertionResult rejections_are_inert = ::testing::AssertionSuccess();
    ::testing::AssertionResult fok_is_atomic = ::testing::AssertionSuccess();
    ::testing::AssertionResult amend_priority = ::testing::AssertionSuccess();
    ::testing::AssertionResult resting_is_reported = ::testing::AssertionSuccess();

    [[nodiscard]] ::testing::AssertionResult all() const {
        for (const auto* verdict : {&book_invariants, &fifo, &conservation, &rejections_are_inert,
                                    &fok_is_atomic, &amend_priority, &resting_is_reported}) {
            if (!*verdict) {
                return *verdict;
            }
        }
        return ::testing::AssertionSuccess();
    }
};

// Watches a sequence of operations on one engine and checks, after every
// single one, every property that can be checked from outside: the book
// invariants, FIFO, per-id conservation, that killed quantity never rests,
// that rejections and unfillable FOKs leave the book bit-for-bit unchanged,
// and the queue-position rules of replace.
class PropertyChecker {
public:
    void observe(std::size_t index, const Operation& operation, const OperationResult& result,
                 const BookSnapshot& before, const OrderBook& book) {
        const auto context = [&] {
            return "operation " + std::to_string(index) + " (" + describe(operation) + "): ";
        };

        if (is_rejection(result)) {
            note(verdicts_.rejections_are_inert, book_unchanged(book, before), context);
        } else if (const auto* request = std::get_if<OrderRequest>(&operation)) {
            on_submit(*request, *std::get<SubmitOutcomeOrError>(result), before, book, context);
        } else if (const auto* cancel = std::get_if<CancelOp>(&operation)) {
            ledger_.on_cancel(cancel->id, *std::get<CancelOutcomeOrError>(result));
        } else {
            on_replace(std::get<ReplaceOp>(operation).request,
                       *std::get<ReplaceOutcomeOrError>(result), before, book, context);
        }

        note(verdicts_.book_invariants, book_invariants_hold(book), context);
        note(verdicts_.fifo, arrivals_.fifo_holds(book), context);
        note(verdicts_.conservation, ledger_.conserved(book), context);
    }

    [[nodiscard]] const Verdicts& verdicts() const noexcept {
        return verdicts_;
    }

    [[nodiscard]] Ledger::Totals totals() const {
        return ledger_.totals();
    }

private:
    template <typename Context>
    static void note(::testing::AssertionResult& verdict, const ::testing::AssertionResult& check,
                     const Context& context) {
        if (verdict && !check) {
            verdict = ::testing::AssertionFailure() << context() << check.message();
        }
    }

    template <typename Context>
    void on_submit(const OrderRequest& request, const SubmitResult& result,
                   const BookSnapshot& before, const OrderBook& book, const Context& context) {
        ledger_.on_submit(request, result);
        note(verdicts_.resting_is_reported, reports_what_rests(book, request.id, result), context);

        if (!result.resting_quantity().is_zero()) {
            arrivals_.record(OrderId{request.id});
        }

        if (result.kill_reason() == KillReason::Unfillable) {
            auto atomic = book_unchanged(book, before);
            if (atomic && !result.trades().empty()) {
                atomic = ::testing::AssertionFailure() << "an unfillable FOK reported trades";
            }
            note(verdicts_.fok_is_atomic, atomic, context);
        }
    }

    template <typename Context>
    void on_replace(const ReplaceRequest& request, const ReplaceResult& result,
                    const BookSnapshot& before, const OrderBook& book, const Context& context) {
        const auto leaves = ledger_.leaves_of(request);
        ledger_.on_replace(request, result);
        note(verdicts_.resting_is_reported,
             reports_what_rests(book, request.replacement.id, result.replacement()), context);

        const OrderId original{request.original_id};
        const OrderId replacement{request.replacement.id};

        if (result.priority_retained()) {
            arrivals_.inherit(original, replacement);
            note(verdicts_.amend_priority,
                 kept_its_place(before, book, request, leaves.value_or(0)), context);
            note(verdicts_.amend_priority,
                 result.replacement().trades().empty()
                     ? ::testing::AssertionSuccess()
                     : ::testing::AssertionFailure() << "a priority-keeping replace traded",
                 context);
            return;
        }

        if (!result.replacement().resting_quantity().is_zero()) {
            arrivals_.record(replacement);
        }
        note(verdicts_.amend_priority, lost_its_place(book, request), context);
    }

    // The resting quantity a result reports is what the book now holds for
    // that id; conservation reads the book, so it cannot catch a result that
    // misreports it.
    static ::testing::AssertionResult reports_what_rests(const OrderBook& book, std::uint64_t id,
                                                         const SubmitResult& result) {
        const auto live = book.find(OrderId{id});
        const std::int64_t held = live ? live->remaining_quantity.value() : 0;
        if (result.resting_quantity().value() == held) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
               << "id " << id << " reported resting " << result.resting_quantity().value()
               << " but the book holds " << held;
    }

    // The book afterwards is the book before with exactly one entry rewritten
    // in its own slot: the original's id, quantity and original quantity give
    // way to the replacement's.
    static ::testing::AssertionResult kept_its_place(const BookSnapshot& before,
                                                     const OrderBook& book,
                                                     const ReplaceRequest& request,
                                                     std::int64_t leaves) {
        BookSnapshot expected = before;
        bool found = false;
        for (auto* orders : {&expected.bids, &expected.asks}) {
            for (Order& order : *orders) {
                if (order.id() == OrderId{request.original_id}) {
                    order = Order{OrderId{request.replacement.id}, order.side(), order.price(),
                                  Quantity{leaves}};
                    found = true;
                }
            }
        }
        if (!found) {
            return ::testing::AssertionFailure()
                   << "original " << request.original_id << " was not in the book";
        }
        return snapshots_match(snapshot_of(book), expected);
    }

    static ::testing::AssertionResult lost_its_place(const OrderBook& book,
                                                     const ReplaceRequest& request) {
        if (contains(book, OrderId{request.original_id})) {
            return ::testing::AssertionFailure()
                   << "original " << request.original_id << " still rests";
        }

        const auto rested = book.find(OrderId{request.replacement.id});
        if (!rested) {
            return ::testing::AssertionSuccess();
        }

        const auto queue = orders_at(book, rested->side, rested->price);
        if (queue.back().id() != rested->id) {
            return ::testing::AssertionFailure()
                   << "replacement " << rested->id.value() << " is not at the back of its level";
        }
        return ::testing::AssertionSuccess();
    }

    ArrivalLog arrivals_;
    Ledger ledger_;
    Verdicts verdicts_;
};

struct RunResult {
    std::vector<OperationResult> results;
    std::vector<Trade> trades;
    BookSnapshot book;
    Verdicts verdicts;
    Ledger::Totals totals;
};

inline void collect_trades(const OperationResult& result, std::vector<Trade>& trades) {
    if (const auto* submit = std::get_if<SubmitOutcomeOrError>(&result); submit && *submit) {
        trades.insert(trades.end(), (*submit)->trades().begin(), (*submit)->trades().end());
    }
    if (const auto* replace = std::get_if<ReplaceOutcomeOrError>(&result); replace && *replace) {
        const auto& replaced = (*replace)->replacement().trades();
        trades.insert(trades.end(), replaced.begin(), replaced.end());
    }
}

// Replays a script against a fresh engine, checking every property after
// every single operation. Checking at the operation, not at the end, is what
// names the one that broke it; an aggregate checked once at the end can be
// satisfied by two errors cancelling out.
inline RunResult run(const std::vector<Operation>& script) {
    MatchingEngine engine;
    PropertyChecker checker;
    RunResult recorded;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const BookSnapshot before = snapshot_of(engine.book());
        OperationResult result = apply(engine, script[index]);

        checker.observe(index, script[index], result, before, engine.book());
        collect_trades(result, recorded.trades);
        recorded.results.push_back(std::move(result));
    }

    recorded.book = snapshot_of(engine.book());
    recorded.verdicts = checker.verdicts();
    recorded.totals = checker.totals();
    return recorded;
}

} // namespace ome::test_support
