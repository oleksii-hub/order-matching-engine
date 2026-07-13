#include "matching/order/order_book.hpp"

#include "core/order.hpp"
#include "matching/order/order_request.hpp"
#include "matching/sequence_number.hpp"
#include "matching/side.hpp"

std::expected<std::vector<Trade>, OrderError> OrderBook::submit_order(const OrderRequest& order) noexcept {
    const auto validate_result = validate_order(order);
    if (!validate_result) {
        return std::unexpected(validate_result.error());
    }

    SequenceNumber sequence = next_sequence;
    ++next_sequence;
    Order internalOrder {order.id, order.side, order.price, order.quantity, order.quantity, sequence};

    std::vector<Trade> trades;
    if (internalOrder.side_ == Side::Bid)
        match_bid(internalOrder, trades);
    else if (internalOrder.side_ == Side::Ask)
        match_ask(internalOrder, trades);

    return trades;
}

std::expected<void, OrderError> OrderBook::validate_order(const OrderRequest& order) noexcept {
    if (order.quantity.is_zero()) {
        return std::unexpected(OrderError::invalidQuantity);
    }

    if (order.price.ticks <= 0) {
        return std::unexpected(OrderError::invalidPrice);
    }

    if (order.id == OrderId{0}) {
        return std::unexpected(OrderError::invalidId);
    }

    return {};
}

Order* OrderBook::best_ask(Price price) noexcept {
    if (const auto& askIt = asks_.find(price); askIt != asks_.end()) {
        return &askIt->second.front();
    }

    return nullptr;
}

Order* OrderBook::best_bid(Price price) noexcept {
    if (const auto& bidIt = bids_.find(price); bidIt != bids_.end()) {
        return &bidIt->second.front();
    }

    return nullptr;
}

void OrderBook::match_bid(Order &order, std::vector<Trade> &trades) noexcept {
    const auto price = order.price_;
    while (const auto bestAsk = best_ask(price)) {
        const Quantity quantity = std::min(bestAsk->remaining_quantity_, order.remaining_quantity_);
        order.reduce_quantity(quantity);
        Trade trade { TradeId {1}, order.id_, bestAsk->id_, bestAsk->price_, quantity, order.sequence_number_ };
        trades.push_back(trade);
        bestAsk->reduce_quantity(quantity);

        if (bestAsk->is_filled())
            asks_.at(price).pop_front();

        if (order.is_filled())
            break;
    }

    if (!order.is_filled())
        bids_[price].add_order(order);
}

void OrderBook::match_ask(Order &order, std::vector<Trade> &trades) noexcept {
    const auto price = order.price_;

    while (auto bestBid = best_bid(price)) {
        const Quantity quantity = std::min(bestBid->remaining_quantity_, order.remaining_quantity_);
        order.reduce_quantity(quantity);
        Trade trade { TradeId {1}, order.id_, bestBid->id_, bestBid->price_, quantity, order.sequence_number_ };
        trades.push_back(trade);
        bestBid->reduce_quantity(quantity);

        if (bestBid->is_filled())
            bids_.at(price).pop_front();

        if (order.is_filled())
            break;
    }

    if (!order.is_filled())
        asks_[price].add_order(order);
}
