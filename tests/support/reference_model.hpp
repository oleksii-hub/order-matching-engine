#pragma once

#include <api/engine_config.hpp>
#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/order_limits.hpp>
#include <api/order_request.hpp>
#include <api/replace_request.hpp>
#include <api/replace_result.hpp>
#include <api/submit_result.hpp>
#include <core/order.hpp>
#include <core/order_type.hpp>
#include <core/time_in_force.hpp>
#include <core/trade.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace ome::test_support {

// A second matching engine, written to be obviously correct rather than fast:
// resting orders in one flat vector, scanned linearly. Complexity bounds
// constrain the engine under test, not its oracle.
//
// It exists because the other tests cannot catch a consistently wrong matcher.
// Invariants, conservation and determinism are all self-consistency properties:
// an engine that always picks the wrong maker satisfies every one.
//
// Where the engine must decide before it mutates, the model simply matches a
// copy of its book and looks at the result. That is the definition of fillable
// quantity and of "would exceed the live-order limit", stated as directly as
// possible, and it shares nothing with how the engine answers the same
// questions.
class ReferenceModel {
public:
    ReferenceModel() = default;

    explicit ReferenceModel(const EngineConfig& config) : config_(config) {}

    std::expected<SubmitResult, OrderError> submit(const OrderRequest& request) {
        if (accepted_ids_.contains(request.id)) {
            return std::unexpected(OrderError::DuplicateId);
        }

        if (const auto fault = field_fault(request, Purpose::Submit)) {
            return std::unexpected(*fault);
        }

        const TimeInForce time_in_force = effective_time_in_force(request);
        Match match = match_against(resting_, OrderId{request.id}, request.side, request.price,
                                    request.quantity);

        if (time_in_force == TimeInForce::FillOrKill && match.remaining > 0) {
            accepted_ids_.insert(request.id);
            return SubmitResult::killed({}, KillReason::Unfillable, Quantity{request.quantity});
        }

        const bool rests = time_in_force == TimeInForce::GoodTillCancel && match.remaining > 0;
        const auto live_after =
            static_cast<std::int64_t>(match.book.size()) + (rests ? std::int64_t{1} : 0);

        if (live_after > config_.max_live_orders) {
            return std::unexpected(OrderError::LiveOrdersLimitExceeded);
        }

        accepted_ids_.insert(request.id);
        commit(std::move(match.book), match.trades.size());

        if (rests) {
            resting_.push_back(Resting{.id = OrderId{request.id},
                                       .side = request.side,
                                       .price = *request.price,
                                       .remaining = match.remaining,
                                       .original = request.quantity,
                                       .arrival = next_arrival_++});
        }

        return result_of(std::move(match.trades), match.remaining, time_in_force);
    }

    std::expected<Quantity, OrderError> cancel(std::uint64_t raw_id) {
        const Resting* order = find(OrderId{raw_id});
        if (order == nullptr) {
            return std::unexpected(OrderError::UnknownOrder);
        }

        const Quantity removed{order->remaining};
        erase(OrderId{raw_id});
        return removed;
    }

    std::expected<ReplaceResult, OrderError> replace(const ReplaceRequest& request) {
        const OrderRequest& replacement = request.replacement;

        if (accepted_ids_.contains(replacement.id)) {
            return std::unexpected(OrderError::DuplicateId);
        }

        Resting* original = find(OrderId{request.original_id});
        if (original == nullptr) {
            return std::unexpected(OrderError::UnknownOriginalOrder);
        }

        if (const auto fault = field_fault(replacement, Purpose::Replace)) {
            return std::unexpected(*fault);
        }

        if (replacement.side != original->side) {
            return std::unexpected(OrderError::SideChangeOnReplace);
        }

        const std::int64_t executed = original->original - original->remaining;
        const std::int64_t new_total = replacement.quantity;

        if (new_total <= executed) {
            return std::unexpected(OrderError::ReplaceQuantityBelowExecuted);
        }

        const std::int64_t leaves = new_total - executed;
        const Quantity cancelled{original->remaining};
        const std::int64_t price = *replacement.price;
        accepted_ids_.insert(replacement.id);

        if (price == original->price && new_total <= original->original) {
            // Same queue slot: the arrival number is kept, everything else is
            // the new order's.
            original->id = OrderId{replacement.id};
            original->remaining = leaves;
            original->original = leaves;
            return ReplaceResult::retained(SubmitResult::rested(Quantity{leaves}), cancelled);
        }

        erase(OrderId{request.original_id});

        Match match =
            match_against(resting_, OrderId{replacement.id}, replacement.side, price, leaves);
        commit(std::move(match.book), match.trades.size());

        if (match.remaining > 0) {
            resting_.push_back(Resting{.id = OrderId{replacement.id},
                                       .side = replacement.side,
                                       .price = price,
                                       .remaining = match.remaining,
                                       .original = leaves,
                                       .arrival = next_arrival_++});
        }

        return ReplaceResult::resubmitted(
            result_of(std::move(match.trades), match.remaining, TimeInForce::GoodTillCancel),
            cancelled);
    }

    [[nodiscard]] std::int64_t live_order_count() const {
        return static_cast<std::int64_t>(resting_.size());
    }

    // Best price first, arrival order within a price -- the ordering
    // resting_orders() produces from the real book.
    [[nodiscard]] std::vector<Order> resting_orders(Side side) const {
        std::vector<Resting> selected;
        for (const Resting& order : resting_) {
            if (order.side == side) {
                selected.push_back(order);
            }
        }

        std::sort(selected.begin(), selected.end(), [side](const Resting& a, const Resting& b) {
            if (a.price != b.price) {
                return side == Side::Buy ? a.price > b.price : a.price < b.price;
            }
            return a.arrival < b.arrival;
        });

        std::vector<Order> orders;
        orders.reserve(selected.size());
        for (const Resting& order : selected) {
            Order rebuilt{order.id, order.side, Price{order.price}, Quantity{order.original}};
            rebuilt.reduce_quantity(Quantity{order.original - order.remaining});
            orders.push_back(rebuilt);
        }
        return orders;
    }

private:
    struct Resting {
        OrderId id;
        Side side;
        std::int64_t price;
        std::int64_t remaining;
        std::int64_t original;
        std::uint64_t arrival;
    };

    struct Match {
        std::vector<Trade> trades;
        std::vector<Resting> book;
        std::int64_t remaining;
    };

    enum class Purpose : std::uint8_t { Submit, Replace };

    // An omitted time in force means GTC for a limit order and IOC for a
    // market order.
    static TimeInForce effective_time_in_force(const OrderRequest& request) {
        if (request.time_in_force) {
            return *request.time_in_force;
        }
        return request.type == OrderType::Market ? TimeInForce::ImmediateOrCancel
                                                 : TimeInForce::GoodTillCancel;
    }

    // The request's own fields, in rejection order.
    static std::optional<OrderError> field_fault(const OrderRequest& request, Purpose purpose) {
        if (request.side != Side::Buy && request.side != Side::Sell) {
            return OrderError::InvalidSide;
        }

        const bool is_limit = request.type == OrderType::Limit;
        const bool is_market = request.type == OrderType::Market;
        const TimeInForce tif = effective_time_in_force(request);
        const bool known_tif = tif == TimeInForce::GoodTillCancel ||
                               tif == TimeInForce::ImmediateOrCancel ||
                               tif == TimeInForce::FillOrKill;

        if ((!is_limit && !is_market) || !known_tif) {
            return OrderError::InvalidOrderTypeTimeInForce;
        }
        if (is_market && tif == TimeInForce::GoodTillCancel) {
            return OrderError::InvalidOrderTypeTimeInForce;
        }
        if (purpose == Purpose::Replace && (!is_limit || tif != TimeInForce::GoodTillCancel)) {
            return OrderError::InvalidOrderTypeTimeInForce;
        }

        if (is_limit && !request.price) {
            return OrderError::LimitOrderRequiresPrice;
        }
        if (is_market && request.price) {
            return OrderError::MarketOrderCarriesPrice;
        }

        if (request.quantity <= 0) {
            return OrderError::InvalidQuantity;
        }
        if (request.quantity > MaxQuantity) {
            return OrderError::QuantityOutOfRange;
        }

        if (request.price && *request.price <= 0) {
            return OrderError::InvalidPrice;
        }
        if (request.price && *request.price > MaxPrice) {
            return OrderError::PriceOutOfRange;
        }

        return std::nullopt;
    }

    static SubmitResult result_of(std::vector<Trade> trades, std::int64_t remaining,
                                  TimeInForce time_in_force) {
        if (remaining == 0) {
            return SubmitResult::fully_filled(std::move(trades));
        }
        if (time_in_force != TimeInForce::GoodTillCancel) {
            return SubmitResult::killed(std::move(trades), KillReason::TimeInForce,
                                        Quantity{remaining});
        }
        if (trades.empty()) {
            return SubmitResult::rested(Quantity{remaining});
        }
        return SubmitResult::partially_filled(std::move(trades), Quantity{remaining});
    }

    // Matches a taker against a copy of `book` and returns that copy as the
    // taker would leave it. A missing limit price is a market order, which
    // crosses anything.
    [[nodiscard]] Match match_against(std::vector<Resting> book, OrderId taker, Side side,
                                      std::optional<std::int64_t> limit_price,
                                      std::int64_t quantity) const {
        std::vector<Trade> trades;
        std::int64_t remaining = quantity;
        TradeId::value_type trade_id = next_trade_;
        const Side opposite = side == Side::Buy ? Side::Sell : Side::Buy;

        while (remaining > 0) {
            Resting* maker = best(book, opposite);

            if (maker == nullptr) {
                break;
            }

            if (limit_price) {
                const bool crosses =
                    side == Side::Buy ? *limit_price >= maker->price : *limit_price <= maker->price;
                if (!crosses) {
                    break;
                }
            }

            const std::int64_t traded = std::min(remaining, maker->remaining);
            trades.push_back(Trade{.trade_id = TradeId{trade_id++},
                                   .maker_order_id = maker->id,
                                   .taker_order_id = taker,
                                   .aggressor_side = side,
                                   .price = Price{maker->price},
                                   .quantity = Quantity{traded}});

            remaining -= traded;
            maker->remaining -= traded;

            if (maker->remaining == 0) {
                const OrderId filled = maker->id;
                std::erase_if(book, [filled](const Resting& order) { return order.id == filled; });
            }
        }

        return Match{.trades = std::move(trades), .book = std::move(book), .remaining = remaining};
    }

    void commit(std::vector<Resting> book, std::size_t trade_count) {
        resting_ = std::move(book);
        next_trade_ += trade_count;
    }

    [[nodiscard]] Resting* find(OrderId id) {
        for (Resting& order : resting_) {
            if (order.id == id) {
                return &order;
            }
        }
        return nullptr;
    }

    // Best price, ties broken by earliest arrival. A linear scan, on purpose.
    [[nodiscard]] static Resting* best(std::vector<Resting>& book, Side side) {
        Resting* found = nullptr;
        for (Resting& order : book) {
            if (order.side != side) {
                continue;
            }
            if (found == nullptr) {
                found = &order;
                continue;
            }
            const bool better =
                side == Side::Buy ? order.price > found->price : order.price < found->price;
            const bool tied = order.price == found->price;
            if (better || (tied && order.arrival < found->arrival)) {
                found = &order;
            }
        }
        return found;
    }

    void erase(OrderId id) {
        std::erase_if(resting_, [id](const Resting& order) { return order.id == id; });
    }

    std::vector<Resting> resting_;
    EngineConfig config_;

    // std::set, not unordered_set: the oracle should share as little machinery
    // with the engine as it can, and nothing here is hot.
    std::set<std::uint64_t> accepted_ids_;
    TradeId::value_type next_trade_{1};
    std::uint64_t next_arrival_{0};
};

} // namespace ome::test_support
