#pragma once

#include <support/book_invariants.hpp>
#include <support/book_view.hpp>

#include <api/order_limits.hpp>
#include <api/order_request.hpp>
#include <core/order.hpp>
#include <core/trade.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <unordered_map>
#include <variant>
#include <vector>

// Operation scripts, and a runner that replays one against a fresh engine.
namespace ome::test_support {

struct CancelOp {
    std::uint64_t id;
};

// A variant rather than a struct with both payloads: a submit carries no cancel
// id and a cancel carries no request, and a struct would have to invent a
// never-read value for the other half.
using Operation = std::variant<OrderRequest, CancelOp>;

inline Operation submit_op(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
    return OrderRequest{id, side, price, quantity};
}

inline Operation cancel_op(std::uint64_t id) {
    return CancelOp{id};
}

// Crossing and non-crossing orders, sweeps across levels, partial fills on both
// sides, cancels of front/middle/back, a duplicate id, and a few rejections.
inline std::vector<Operation> mixed_script() {
    return {
        submit_op(1, Side::Buy, 50, 100),
        submit_op(2, Side::Buy, 49, 50),
        submit_op(3, Side::Buy, 50, 30),
        submit_op(4, Side::Sell, 52, 80),
        submit_op(5, Side::Sell, 51, 40),
        cancel_op(2),
        submit_op(6, Side::Sell, 50, 60),
        submit_op(7, Side::Buy, 52, 200),
        submit_op(8, Side::Buy, 48, 70),
        cancel_op(8),
        submit_op(9, Side::Sell, 47, 25),
        submit_op(10, Side::Sell, 55, 90),
        submit_op(11, Side::Buy, 55, 45),
        submit_op(12, Side::Buy, 0, 10),
        submit_op(13, Side::Sell, 60, 0),
        cancel_op(999),
        submit_op(14, Side::Sell, 60, 35),
        submit_op(14, Side::Sell, 61, 15),
        submit_op(15, Side::Buy, 60, 20),
        cancel_op(14),
        submit_op(16, Side::Buy, 100, 500),
        submit_op(17, Side::Sell, 30, 500),
        submit_op(16, Side::Buy, 50, 0),
        submit_op(18, Side::Buy, 50, MaxQuantity + 1),
        submit_op(19, Side::Buy, MaxPrice + 1, 10),
    };
}

// Most submissions carry a fresh id: an id is spent permanently, so a pool of
// recycled ones would degenerate into nothing but duplicate rejections.
// Duplicates, cancels of dead ids and malformed fields are mixed in at rates
// that leave the matcher the majority of the work.
//
// Reproducibility caveat: mt19937 is bit-portable, but what
// uniform_int_distribution makes of it is implementation-defined, so a seed
// names one script per standard library, not one script everywhere. Every test
// stays self-consistent either way; only reproducing a failing seed across
// standard libraries is affected.
inline std::vector<Operation> random_script(std::uint32_t seed, std::size_t length) {
    std::mt19937 rng{seed};
    std::uniform_int_distribution<int> side_dist{0, 1};
    std::uniform_int_distribution<std::int64_t> price_dist{45, 55};
    std::uniform_int_distribution<std::int64_t> quantity_dist{1, 50};
    std::uniform_int_distribution<int> action_dist{0, 99};
    std::uniform_int_distribution<int> malformed_dist{0, 3};

    std::vector<Operation> script;
    std::vector<std::uint64_t> issued;
    std::uint64_t next_id = 1;

    auto pick_issued = [&] {
        std::uniform_int_distribution<std::size_t> pick{0, issued.size() - 1};
        return issued[pick(rng)];
    };

    while (script.size() < length) {
        const int action = action_dist(rng);
        const Side side = side_dist(rng) == 0 ? Side::Buy : Side::Sell;
        const std::int64_t price = price_dist(rng);
        const std::int64_t quantity = quantity_dist(rng);

        // ~25%: withdraw an id already issued. Most are filled or cancelled by
        // now, so rejected cancels are exercised as much as accepted ones.
        if (action < 25 && !issued.empty()) {
            script.push_back(cancel_op(pick_issued()));
            continue;
        }

        // ~8%: re-use a spent id. Always a DuplicateId rejection.
        if (action < 33 && !issued.empty()) {
            script.push_back(submit_op(pick_issued(), side, price, quantity));
            continue;
        }

        // ~6%: one field outside its accepted range. The id is deliberately
        // the *next* fresh one and is not recorded as issued, so the following
        // submit reuses it -- pinning that a rejected submission spends no id.
        if (action < 39) {
            switch (malformed_dist(rng)) {
                case 0: script.push_back(submit_op(next_id, side, price, 0)); break;
                case 1: script.push_back(submit_op(next_id, side, price, -quantity)); break;
                case 2: script.push_back(submit_op(next_id, side, price, MaxQuantity + 1)); break;
                default: script.push_back(submit_op(next_id, side, MaxPrice + 1, quantity)); break;
            }
            continue;
        }

        const std::uint64_t id = next_id++;
        script.push_back(submit_op(id, side, price, quantity));
        issued.push_back(id);
    }

    return script;
}

// Arrival order is the one invariant the book cannot be asked about: a level
// hands back its orders in queue order, which is the very thing under test.
// The log remembers independently when each order arrived.
class ArrivalLog {
public:
    // Called when a submission leaves a remainder resting -- the moment it
    // joins a queue.
    void record(OrderId id) {
        const auto [_, inserted] = sequence_.try_emplace(id, next_++);
        EXPECT_TRUE(inserted) << "order " << id.value() << " rested twice";
    }

    // Within one price level, arrival numbers must only increase: matching
    // consumes from the front, new orders join the back, and a partial fill
    // moves nobody.
    [[nodiscard]] ::testing::AssertionResult fifo_holds(const OrderBook& book) const {
        for (const Side side : {Side::Buy, Side::Sell}) {
            for (const Price price : book.level_prices(side)) {
                std::optional<std::uint64_t> previous;

                for (const Order& order : book.orders_at(side, price)) {
                    const auto it = sequence_.find(order.order_id());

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
    ::testing::AssertionResult conservation = ::testing::AssertionSuccess();
};

// Replays a script against a fresh engine. After every single operation it
// re-checks every invariant -- the book is uncrossed, resting quantities are
// positive, no level is empty, queues are in arrival order -- plus that the
// submission conserved its quantity and that a rejected operation changed
// nothing. Checking at the operation, not at the end, is what names the one
// that broke it.
inline RunResult run(const std::vector<Operation>& script) {
    MatchingEngine engine;
    RunResult result;
    ArrivalLog arrivals;

    for (std::size_t index = 0; index < script.size(); ++index) {
        const Operation& operation = script[index];

        const auto before_bids = resting_orders(engine.book(), Side::Buy);
        const auto before_asks = resting_orders(engine.book(), Side::Sell);
        bool rejected = false;

        if (const auto* request = std::get_if<OrderRequest>(&operation)) {
            const auto outcome = engine.submit(*request);
            rejected = !outcome.has_value();

            if (outcome) {
                std::int64_t executed = 0;
                for (const Trade& trade : outcome->trades) {
                    executed += trade.quantity.value();
                    result.trades.push_back(trade);
                }

                result.submitted_quantity += request->quantity;
                result.traded_quantity += executed;

                if (!outcome->resting_quantity.is_zero()) {
                    arrivals.record(OrderId{request->id});
                }

                // Per submission, at the operation that produced it: an
                // aggregate checked once at the end of a run can be satisfied
                // by two errors cancelling out.
                const std::int64_t accounted = executed + outcome->resting_quantity.value();
                if (result.conservation && accounted != request->quantity) {
                    result.conservation = ::testing::AssertionFailure()
                                          << "submit " << index << " (id " << request->id
                                          << "): executed " << executed << " + resting "
                                          << outcome->resting_quantity.value() << " = " << accounted
                                          << ", submitted " << request->quantity;
                }
            }
        } else {
            const auto outcome = engine.cancel(std::get<CancelOp>(operation).id);
            rejected = !outcome.has_value();
            if (outcome) {
                result.cancelled_quantity += outcome->value();
            }
        }

        if (result.invariants) {
            auto held = book_invariants_hold(engine.book());
            if (held) {
                held = arrivals.fifo_holds(engine.book());
            }
            if (!held) {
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
                    << "rejected operation " << index
                    << " changed the book: " << (bids ? asks.message() : bids.message());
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
