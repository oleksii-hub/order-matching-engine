#include "matching/matching_engine.hpp"

#include "book/order_book.hpp"
#include "core/order_request.hpp"
#include "core/trade_id.hpp"
#include "core/order.hpp"
#include "core/trade.hpp"

namespace ome {

std::expected<std::vector<Trade>, OrderError> MatchingEngine::submit(const OrderRequest& order) noexcept {
    const auto validate_result = validate(order);
    if (!validate_result) {
        return std::unexpected(validate_result.error());
    }

    SequenceNumber sequence = next_sequence_;
    Order internal_order {order.id, order.side, order.price, order.quantity, sequence};
    ++next_sequence_;

    std::vector<Trade> trades;
    match(internal_order, trades);

    return trades;
}

std::expected<void, OrderError> MatchingEngine::validate(const OrderRequest& order) noexcept {
    if (order.quantity.is_zero()) {
        return std::unexpected(OrderError::InvalidQuantity);
    }

    if (order.price.ticks() <= 0) {
        return std::unexpected(OrderError::InvalidPrice);
    }

    if (order.id == OrderId{0}) {
        return std::unexpected(OrderError::InvalidId);
    }

    return {};
}

void MatchingEngine::match(Order &order, std::vector<Trade> &trades) noexcept {
    Side opposite_side = (order.side() == Side::Sell) ? Side::Buy : Side::Sell;
    const auto price = order.price();

    while (!order.is_filled()) {
        const auto resting = order_book_.front(opposite_side);
        if (resting == nullptr)
            break;

        const bool is_match =
            (order.side() == Side::Buy && price >= resting->price()) ||
            (order.side() == Side::Sell && price <= resting->price());

        if (!is_match)
            break;

        const Quantity quantity = std::min(resting->remaining_quantity(), order.remaining_quantity());
        order.reduce_quantity(quantity);
        resting->reduce_quantity(quantity);

        Trade trade {
            TradeId{ next_trade_++ },
            resting->order_id(),
            order.order_id(),
            resting->price(),
            quantity,
            order.sequence_number()
        };

        trades.push_back(trade);

        if (resting->is_filled())
            order_book_.pop_front(opposite_side, resting->price());
    }

    if (!order.is_filled())
        order_book_.add_order(order);
}

} // namespace ome
