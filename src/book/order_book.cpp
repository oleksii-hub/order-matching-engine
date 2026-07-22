#include "book/order_book.hpp"

#include "core/order.hpp"

namespace ome {

void OrderBook::add_order(const Order &order) {
    if (order.side() == Side::Buy) {
        bids_[order.price()].add_order(order);
    }

    if (order.side() == Side::Sell) {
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
    if (const auto& bid_it = bids_.find(price);
        bid_it != bids_.end()) {
        return bid_it->second.get_orders();
    }

    return {};
}

std::vector<Order> OrderBook::ask_orders_at(Price price) const noexcept {
    if (const auto& ask_it = asks_.find(price);
        ask_it != asks_.end()) {
        return ask_it->second.get_orders();
    }

    return {};
}

Order* OrderBook::front(Side side) noexcept {
    if (side == Side::Buy) {
        if (bids_.empty()) {
            return nullptr;
        }

        return &bids_.begin()->second.front();
    }

    if (side == Side::Sell) {
        if (asks_.empty()) {
            return nullptr;
        }

        return &asks_.begin()->second.front();
    }

    return nullptr;
}

void OrderBook::pop_front(Side side, Price price) noexcept {
    if (side == Side::Buy) {
        if (const auto& bid_it = bids_.find(price); bid_it != bids_.end()) {
            bid_it->second.pop_front();
            if (bid_it->second.empty()) {
                bids_.erase(bid_it);
            }
        }
    }

    if (side == Side::Sell) {
        if (const auto& ask_it = asks_.find(price); ask_it != asks_.end()) {
            ask_it->second.pop_front();
            if (ask_it->second.empty()) {
                asks_.erase(ask_it);
            }
        }
    }
}

} // namespace ome