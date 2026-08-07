#include "matching/matching_engine.hpp"

#include <algorithm>

#include "api/order_request.hpp"
#include "book/order_book.hpp"
#include "core/order.hpp"
#include "core/trade.hpp"
#include "core/trade_id.hpp"
#include "diagnostics/assert.hpp"
#include "validation/order_validator.hpp"

namespace ome {

std::expected<SubmitResult, OrderError> MatchingEngine::submit(const OrderRequest& order) noexcept {
    const OrderId id{order.id};
    if (accepted_ids_.contains(id)) {
        return std::unexpected(OrderError::DuplicateId);
    }

    const auto validate_result = validate_order_request(order);
    if (!validate_result) {
        return std::unexpected(validate_result.error());
    }

    accepted_ids_.insert(id);

    Order internal_order{id, order.side, Price{order.price}, Quantity{order.quantity}};
    std::vector<Trade> trades;
    match(internal_order, trades);

    return SubmitResult{std::move(trades), internal_order.remaining_quantity()};
}

std::expected<Quantity, OrderError> MatchingEngine::cancel(std::uint64_t order_id) noexcept {
    if (const auto remove_result = order_book_.remove(OrderId{order_id});
        remove_result.has_value()) {
        return remove_result.value();
    }

    return std::unexpected(OrderError::UnknownOrder);
}

void MatchingEngine::match(Order& order, std::vector<Trade>& trades) {
    const Side opposite_side = opposite(order.side());
    const auto price = order.price();

    while (!order.is_filled()) {
        const auto resting = order_book_.best_order(opposite_side);
        if (!resting || !crosses(order.side(), price, resting->price)) {
            break;
        }

        const Quantity quantity = std::min(resting->remaining_quantity, order.remaining_quantity());
        OME_ASSERT_MSG(!quantity.is_zero(), "zero quantity can cause infinite loop");

        Trade trade{.trade_id = TradeId{next_trade_++},
                    .maker_order_id = resting->id,
                    .taker_order_id = order.order_id(),
                    .aggressor_side = order.side(),
                    .price = resting->price,
                    .quantity = quantity};

        trades.push_back(trade);

        order.reduce_quantity(quantity);
        auto remaining = order_book_.reduce_best(opposite_side, quantity);
        OME_ASSERT_MSG(remaining.has_value(), "the best order is not found");
    }

    if (!order.is_filled()) {
        order_book_.add(order);
    }
}

} // namespace ome
