#include "matching/matching_engine.hpp"

#include "book/order_book.hpp"
#include "core/order_request.hpp"
#include "core/trade_id.hpp"
#include "core/order.hpp"
#include "core/trade.hpp"

std::expected<std::vector<Trade>, OrderError> MatchingEngine::submit(const OrderRequest& order) noexcept {
    const auto validate_result = validate(order);
    if (!validate_result) {
        return std::unexpected(validate_result.error());
    }

    SequenceNumber sequence = next_sequence;
    Order internalOrder {order.id, order.side, order.price, order.quantity, sequence};
    ++next_sequence;

    std::vector<Trade> trades;
    match(internalOrder, trades);

    return trades;
}

std::expected<void, OrderError> MatchingEngine::validate(const OrderRequest& order) noexcept {
    if (order.quantity.is_zero()) {
        return std::unexpected(OrderError::invalidQuantity);
    }

    if (order.price.ticks() <= 0) {
        return std::unexpected(OrderError::invalidPrice);
    }

    if (order.id == OrderId{0}) {
        return std::unexpected(OrderError::invalidId);
    }

    return {};
}

void MatchingEngine::match(Order &order, std::vector<Trade> &trades) const noexcept {
    Side oppositeSide = (order.side() == Side::Ask) ? Side::Bid : Side::Ask;
    const auto price = order.price();

    while (!order.is_filled()) {
        const auto resting = order_book_.front(oppositeSide);
        if (resting == nullptr)
            break;

        bool isMatch =
            (order.side() == Side::Bid && price >= resting->price()) ||
            (order.side() == Side::Ask && price <= resting->price());

        if (!isMatch)
            break;

        const Quantity quantity = std::min(resting->remaining_quantity(), order.remaining_quantity());
        order.reduce_quantity(quantity);
        resting->reduce_quantity(quantity);

        Trade trade {
            TradeId{1},
            resting->order_id(),
            order.order_id(),
            resting->price(),
            quantity,
            order.sequence_number()
        };
        trades.push_back(trade);

        if (resting->is_filled())
            order_book_.pop_front(oppositeSide, resting->price());
    }

    if (!order.is_filled())
        order_book_.add_order(order);
}
