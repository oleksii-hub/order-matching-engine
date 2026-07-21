#include "book/order_book.hpp"

#include "core/order.hpp"

void OrderBook::add_order(const Order &order) noexcept {
    if (order.side() == Side::Bid) {
        bids_[order.price()].add_order(order);
    }

    if (order.side() == Side::Ask) {
        asks_[order.price()].add_order(order);
    }
}

std::optional<Price> OrderBook::best_ask_price() const noexcept {
    if (asks_.empty()) {
        return std::nullopt;
    }

    return asks_.begin()->first;
}

std::optional<Price> OrderBook::best_bid_price() const noexcept {
    if (bids_.empty()) {
        return std::nullopt;
    }

    return bids_.begin()->first;
}


std::vector<Order> OrderBook::bid_orders_at(Price price) const noexcept {
    if (const auto& bidIt = bids_.find(price);
        bidIt != bids_.end()) {
        return bidIt->second.get_orders();
        }

    return {};
}

std::vector<Order> OrderBook::ask_orders_at(Price price) const noexcept {
    if (const auto& askIt = asks_.find(price);
        askIt != asks_.end()) {
        return askIt->second.get_orders();
        }

    return {};
}

Order* OrderBook::front(Side side) noexcept {
    if (side == Side::Bid) {
        if (bids_.empty()) {
            return nullptr;
        }

        return &bids_.begin()->second.front();
    }

    if (side == Side::Ask) {
        if (asks_.empty()) {
            return nullptr;
        }

        return &asks_.begin()->second.front();
    }

    return nullptr;
}

void OrderBook::pop_front(Side side, Price price) noexcept {
    if (side == Side::Bid) {
        if (const auto& bidIt = bids_.find(price); bidIt != bids_.end()) {
            bidIt->second.pop_front();
            if (bidIt->second.empty()) {
                bids_.erase(bidIt);
            }
        }
    }

    if (side == Side::Ask) {
        if (const auto& askIt = asks_.find(price); askIt != asks_.end()) {
            askIt->second.pop_front();
            if (askIt->second.empty()) {
                asks_.erase(askIt);
            }
        }
    }
}