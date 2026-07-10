#include "matching/order/order_book.hpp"

#include "matching/order/order_request.hpp"
#include "matching/order/order.hpp"
#include "matching/side.hpp"
#include "matching/sequence_number.hpp"

std::vector<Trade> OrderBook::submit_order(OrderRequest order) noexcept {
    SequenceNumber sequence = next_sequence;
    ++next_sequence;
    Order internalOrder {OrderId{1}, order.side, order.price, order.quantity, order.quantity, sequence };

    std::vector<Trade> trades;
    if (internalOrder.side_ == Side::Bid)
        match_ask(internalOrder, trades);
    else if (internalOrder.side_ == Side::Ask)
        match_ask(internalOrder, trades);

    return trades;
}

std::optional<Order> OrderBook::best_ask(Price price) const noexcept {
    if (const auto& askIt = asks_.find(price); askIt != asks_.end()) {
        return askIt->second.front();
    }

    return {};
}

std::optional<Order> OrderBook::best_bid(Price price) const noexcept {
    if (const auto& bidIt = bids_.find(price); bidIt != bids_.end()) {
        return bidIt->second.front();
    }

    return {};
}

void OrderBook::match_bid(Order &order, std::vector<Trade> &trades) noexcept {
    while (auto bestAsk = best_ask(order.price_)) {
        const Quantity quantity = std::min(bestAsk->remaining_quantity_, order.remaining_quantity_);
        order.reduce_quantity(quantity);
        Trade trade { TradeId {1}, order.id_, bestAsk->id_, bestAsk->price_, quantity, order.sequence_number_ };
        trades.push_back(trade);
        bestAsk->reduce_quantity(quantity);

        if (order.is_filled())
            break;
    }

    if (!order.is_filled())
        bids_[order.price_].add_order(order);
}

void OrderBook::match_ask(Order &order, std::vector<Trade> &trades) noexcept {
    while (auto bestBid = best_bid(order.price_)) {
        const Quantity quantity = std::min(bestBid->remaining_quantity_, order.remaining_quantity_);
        order.reduce_quantity(quantity);
        Trade trade { TradeId {1}, order.id_, bestBid->id_, bestBid->price_, quantity, order.sequence_number_ };
        trades.push_back(trade);
        bestBid->reduce_quantity(quantity);

        if (order.is_filled())
            break;
    }

    if (!order.is_filled())
        bids_[order.price_].add_order(order);
}
