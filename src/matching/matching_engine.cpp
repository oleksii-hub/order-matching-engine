#include "matching/matching_engine.hpp"

#include "api/order_limits.hpp"
#include "api/order_request.hpp"
#include "book/order_book.hpp"
#include "core/order.hpp"
#include "core/trade.hpp"
#include "core/trade_id.hpp"
#include "diagnostics/assert.hpp"
#include "matching/incoming_order.hpp"
#include "validation/order_validator.hpp"

#include <utility>
#include <vector>

namespace ome {

namespace {

[[nodiscard]] constexpr bool retains_priority(const OrderSnapshot& original, Price new_price,
                                              Quantity leaves) noexcept {
    return new_price == original.price && leaves <= original.remaining_quantity;
}

[[nodiscard]] constexpr Trade make_trade(TradeId id, const IncomingOrder& taker,
                                         const MakerFill& fill) noexcept {
    return Trade{.trade_id = id,
                 .maker_order_id = fill.maker_id,
                 .taker_order_id = taker.id(),
                 .aggressor_side = taker.side(),
                 .price = fill.price,
                 .quantity = fill.quantity};
}

} // namespace

struct MatchingEngine::SubmitPlan {
    IncomingOrder order;
};

struct MatchingEngine::ReplacePlan {
    OrderSnapshot original;
    IncomingOrder replacement;
    bool priority_retained;
};

MatchingEngine::MatchingEngine(const EngineConfig& config) noexcept : config_(config) {
    OME_ASSERT_MSG(config_.max_live_orders > 0 && config_.max_live_orders <= MaxLiveOrders,
                   "the live-order bound must be positive and at most MaxLiveOrders");
}

std::expected<SubmitResult, OrderError>
MatchingEngine::submit(const OrderRequest& request) noexcept {
    return check_submit(request).transform([this](const SubmitPlan& plan) { return commit(plan); });
}

std::expected<ReplaceResult, OrderError>
MatchingEngine::replace(const ReplaceRequest& request) noexcept {
    return check_replace(request).transform(
        [this](const ReplacePlan& plan) { return commit(plan); });
}

std::expected<MatchingEngine::SubmitPlan, OrderError>
MatchingEngine::check_submit(const OrderRequest& request) const noexcept {
    const OrderId id{request.id};
    if (accepted_ids_.contains(id)) {
        return std::unexpected(OrderError::DuplicateId);
    }

    const auto validated = OrderValidator::parse_submit(request);
    if (!validated) {
        return std::unexpected(validated.error());
    }

    const IncomingOrder order{id, *validated};
    if (order_book_.live_order_count() >= config_.max_live_orders && would_rest(order)) {
        return std::unexpected(OrderError::LiveOrdersLimitExceeded);
    }

    return SubmitPlan{.order = order};
}

std::expected<MatchingEngine::ReplacePlan, OrderError>
MatchingEngine::check_replace(const ReplaceRequest& request) const noexcept {
    const OrderId id{request.replacement.id};
    if (accepted_ids_.contains(id)) {
        return std::unexpected(OrderError::DuplicateId);
    }

    const auto original = order_book_.find(OrderId{request.original_id});
    if (!original) {
        return std::unexpected(OrderError::UnknownOriginalOrder);
    }

    const auto validated = OrderValidator::parse_replacement(request.replacement);
    if (!validated) {
        return std::unexpected(validated.error());
    }

    if (validated->side() != original->side) {
        return std::unexpected(OrderError::SideChangeOnReplace);
    }

    const Quantity executed = original->original_quantity - original->remaining_quantity;
    if (validated->quantity() <= executed) {
        return std::unexpected(OrderError::ReplaceQuantityBelowExecuted);
    }

    const Quantity leaves = validated->quantity() - executed;
    return ReplacePlan{
        .original = *original,
        .replacement = IncomingOrder{id, *validated, leaves},
        .priority_retained = retains_priority(*original, validated->price(), leaves),
    };
}

SubmitResult MatchingEngine::commit(const SubmitPlan& plan) noexcept {
    accepted_ids_.insert(plan.order.id());
    return execute(plan.order);
}

ReplaceResult MatchingEngine::commit(const ReplacePlan& plan) noexcept {
    accepted_ids_.insert(plan.replacement.id());
    if (plan.priority_retained) {
        return ReplaceResult::retained(replace_retaining_priority(plan),
                                       plan.original.remaining_quantity);
    }

    return ReplaceResult::resubmitted(cancel_and_resubmit(plan), plan.original.remaining_quantity);
}

std::expected<Quantity, OrderError> MatchingEngine::cancel(std::uint64_t order_id) noexcept {
    if (const auto cancelled = order_book_.remove(OrderId{order_id})) {
        return *cancelled;
    }

    return std::unexpected(OrderError::UnknownOrder);
}

bool MatchingEngine::would_rest(const IncomingOrder& order) const noexcept {
    if (!order.resting_price()) {
        return false;
    }

    const auto best = order_book_.best_price(opposite(order.side()));
    return !best || !order.crosses(*best);
}

SubmitResult MatchingEngine::execute(IncomingOrder order) noexcept {
    if (order.time_in_force() == TimeInForce::FillOrKill && !can_fill_completely(order)) {
        return SubmitResult::killed({}, KillReason::Unfillable, order.remaining_quantity());
    }

    auto trades = sweep(order);
    return dispose_remainder(order, std::move(trades));
}

std::vector<Trade> MatchingEngine::sweep(IncomingOrder& order) noexcept {
    std::vector<Trade> trades;
    const Side maker_side = opposite(order.side());

    while (!order.is_filled()) {
        const auto best = order_book_.best_price(maker_side);
        if (!best || !order.crosses(*best)) {
            break;
        }

        const MakerFill fill = order_book_.fill_best(maker_side, order.remaining_quantity());
        order.reduce_quantity(fill.quantity);
        trades.push_back(make_trade(TradeId{next_trade_++}, order, fill));
    }

    return trades;
}

SubmitResult MatchingEngine::dispose_remainder(const IncomingOrder& order,
                                               std::vector<Trade> trades) noexcept {
    if (order.is_filled()) {
        return SubmitResult::fully_filled(std::move(trades));
    }

    if (const auto resting = order.resting_order()) {
        order_book_.add(*resting);
        OME_ASSERT(order_book_.live_order_count() <= config_.max_live_orders);

        if (!order.has_traded()) {
            OME_ASSERT(trades.empty());
            return SubmitResult::rested(order.remaining_quantity());
        }

        return SubmitResult::partially_filled(std::move(trades), order.remaining_quantity());
    }

    OME_ASSERT_MSG(order.time_in_force() != TimeInForce::FillOrKill,
                   "a FOK that passed the fillable scan must fill");
    return SubmitResult::killed(std::move(trades), KillReason::TimeInForce,
                                order.remaining_quantity());
}

bool MatchingEngine::can_fill_completely(const IncomingOrder& order) const noexcept {
    const std::int64_t needed = order.remaining_quantity().value();
    std::int64_t total_available = 0;
    order_book_.for_each_level(
        opposite(order.side()), [&](Price price, const PriceLevel& level) noexcept {
            if (!order.crosses(price)) {
                return LevelScan::Stop;
            }

            for (const Order& resting_order : level) {
                total_available += resting_order.remaining_quantity().value();
                if (total_available >= needed) {
                    return LevelScan::Stop;
                }
            }

            return LevelScan::Continue;
        });

    return total_available >= needed;
}

SubmitResult MatchingEngine::replace_retaining_priority(const ReplacePlan& plan) noexcept {
    const Quantity leaves = plan.replacement.remaining_quantity();
    order_book_.amend_in_place(plan.original.id, Order{plan.replacement.id(), plan.original.side,
                                                       plan.original.price, leaves});
    return SubmitResult::rested(leaves);
}

SubmitResult MatchingEngine::cancel_and_resubmit(const ReplacePlan& plan) noexcept {
    const auto cancelled = order_book_.remove(plan.original.id);
    OME_ASSERT(cancelled == plan.original.remaining_quantity);
    return execute(plan.replacement);
}

} // namespace ome
