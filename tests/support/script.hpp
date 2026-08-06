#ifndef OME_TESTS_SUPPORT_SCRIPT_HPP
#define OME_TESTS_SUPPORT_SCRIPT_HPP

#include <support/book_invariants.hpp>
#include <support/book_view.hpp>

#include <api/order_request.hpp>
#include <core/order.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

// Operation scripts, and a runner that replays one against a fresh engine.
namespace ome::test_support {

struct Operation {
    enum class Kind { Submit, Cancel };

    Kind kind = Kind::Submit;
    OrderRequest request{0, Side::Buy, 0, 0};
    OrderId cancel_id = OrderId::invalid();
};

inline Operation submit_op(std::uint64_t id, Side side, std::int64_t price,
                           std::int64_t quantity) {
    return Operation{.kind = Operation::Kind::Submit,
                     .request = OrderRequest{id, side, price, quantity},
                     .cancel_id = OrderId::invalid()};
}

inline Operation cancel_op(std::uint64_t id) {
    return Operation{.kind = Operation::Kind::Cancel,
                     .request = OrderRequest{0, Side::Buy, 0, 0},
                     .cancel_id = OrderId{id}};
}

// Crossing and non-crossing orders, sweeps across levels, partial fills on both
// sides, cancels of front/middle/back, a reused id, and a few rejections.
inline std::vector<Operation> mixed_script() {
    return {
        submit_op(1, Side::Buy, 50, 100),   submit_op(2, Side::Buy, 49, 50),
        submit_op(3, Side::Buy, 50, 30),    submit_op(4, Side::Sell, 52, 80),
        submit_op(5, Side::Sell, 51, 40),   cancel_op(2),
        submit_op(6, Side::Sell, 50, 60),   submit_op(7, Side::Buy, 52, 200),
        submit_op(8, Side::Buy, 48, 70),    cancel_op(8),
        submit_op(9, Side::Sell, 47, 25),   submit_op(10, Side::Sell, 55, 90),
        submit_op(11, Side::Buy, 55, 45),   submit_op(12, Side::Buy, 0, 10),
        submit_op(13, Side::Sell, 60, 0),   cancel_op(999),
        submit_op(14, Side::Sell, 60, 35),  submit_op(14, Side::Sell, 61, 15),
        submit_op(15, Side::Buy, 60, 20),   cancel_op(14),
        submit_op(16, Side::Buy, 100, 500), submit_op(17, Side::Sell, 30, 500),
    };
}

// Ids are drawn from a pool that retires and reuses them, so id reuse after a
// fill or a cancel is exercised rather than assumed away.
inline std::vector<Operation> random_script(std::uint32_t seed, std::size_t length) {
    std::mt19937 rng{seed};
    std::uniform_int_distribution<int> side_dist{0, 1};
    std::uniform_int_distribution<std::int64_t> price_dist{45, 55};
    std::uniform_int_distribution<std::int64_t> quantity_dist{1, 50};
    std::uniform_int_distribution<int> action_dist{0, 9};
    std::uniform_int_distribution<std::uint64_t> id_dist{1, 40};

    std::vector<Operation> script;
    std::vector<std::uint64_t> seen;

    while (script.size() < length) {
        // Roughly three in ten withdraw an earlier id. Many will already be
        // filled or cancelled -- rejected cancels are part of the point.
        if (action_dist(rng) < 3 && !seen.empty()) {
            std::uniform_int_distribution<std::size_t> pick{0, seen.size() - 1};
            script.push_back(cancel_op(seen[pick(rng)]));
            continue;
        }

        const std::uint64_t id = id_dist(rng);
        const Side side = side_dist(rng) == 0 ? Side::Buy : Side::Sell;
        script.push_back(submit_op(id, side, price_dist(rng), quantity_dist(rng)));
        seen.push_back(id);
    }

    return script;
}

struct RunResult {
    std::vector<Trade> trades;
    std::vector<Order> bids;
    std::vector<Order> asks;

    std::int64_t submitted_quantity = 0;
    std::int64_t traded_quantity = 0;
    std::int64_t cancelled_quantity = 0;

    // Checks made during the run. Returned rather than asserted in place: a
    // helper that asserts internally makes its caller's name a lie, and
    // deleting the assertion would silently gut every test that uses it.
    ::testing::AssertionResult invariants = ::testing::AssertionSuccess();
    ::testing::AssertionResult rejections_are_inert = ::testing::AssertionSuccess();
};

// Replays a script against a fresh engine, checking after every operation that
// the book invariants hold and that a rejected operation changed nothing.
inline RunResult run(const std::vector<Operation>& script) {
    MatchingEngine engine;
    RunResult result;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const Operation& operation = script[index];

        const auto before_bids = resting_orders(engine.book(), Side::Buy);
        const auto before_asks = resting_orders(engine.book(), Side::Sell);
        bool rejected = false;

        if (operation.kind == Operation::Kind::Submit) {
            const auto outcome = engine.submit(operation.request);
            rejected = !outcome.has_value();
            if (outcome) {
                result.submitted_quantity += operation.request.quantity;
                for (const Trade& trade : *outcome) {
                    result.traded_quantity += trade.quantity.value();
                    result.trades.push_back(trade);
                }
            }
        } else {
            const auto outcome = engine.cancel(operation.cancel_id);
            rejected = !outcome.has_value();
            if (outcome) {
                result.cancelled_quantity += outcome->value();
            }
        }

        if (result.invariants) {
            if (auto held = book_invariants_hold(engine.book()); !held) {
                result.invariants = ::testing::AssertionFailure()
                                    << "after operation " << index << ": " << held.message();
            }
        }

        if (rejected && result.rejections_are_inert) {
            const auto bids =
                orders_match(resting_orders(engine.book(), Side::Buy), before_bids, "bids");
            const auto asks =
                orders_match(resting_orders(engine.book(), Side::Sell), before_asks, "asks");
            if (!bids || !asks) {
                result.rejections_are_inert =
                    ::testing::AssertionFailure()
                    << "rejected operation " << index << " changed the book: "
                    << (bids ? asks.message() : bids.message());
            }
        }
    }

    result.bids = resting_orders(engine.book(), Side::Buy);
    result.asks = resting_orders(engine.book(), Side::Sell);
    return result;
}

inline std::int64_t total_resting(const RunResult& result) {
    std::int64_t total = 0;
    for (const auto& order : result.bids) {
        total += order.remaining_quantity().value();
    }
    for (const auto& order : result.asks) {
        total += order.remaining_quantity().value();
    }
    return total;
}

} // namespace ome::test_support

#endif // OME_TESTS_SUPPORT_SCRIPT_HPP
