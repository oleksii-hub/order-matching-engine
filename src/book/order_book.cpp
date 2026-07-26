#include "book/order_book.hpp"

#include "core/order.hpp"

namespace ome {

void OrderBook::add_order(const Order& order) {
    if (order.side() == Side::Buy) {
        bids_[order.price()].add_order(order);
    } else {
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

const Order* OrderBook::front(Side side) const noexcept {
    if (auto* price_level = front_price_level(side)) {
        return &price_level->front();
    }

    return nullptr;
}

std::vector<Order> OrderBook::orders_at(Side side, Price price) const {
    if (side == Side::Buy) {
        if (const auto& bid_it = bids_.find(price); bid_it != bids_.end()) {
            return bid_it->second.get_orders();
        }
    } else {
        if (const auto& ask_it = asks_.find(price); ask_it != asks_.end()) {
            return ask_it->second.get_orders();
        }
    }

    return {};
}

void OrderBook::reduce_front(Side side, Quantity quantity) noexcept {
    PriceLevel* price_level = front_price_level(side);
    OME_ASSERT(price_level != nullptr);

    price_level->front().reduce_quantity(quantity);
}

void OrderBook::fill_front(Side side, Quantity quantity) noexcept {
    PriceLevel* price_level = front_price_level(side);
    OME_ASSERT(price_level != nullptr);

    price_level->front().reduce_quantity(quantity);

    if (price_level->front().is_filled()) {
        pop_front(side);
    }
}

void OrderBook::pop_front(Side side) noexcept {
    PriceLevel* price_level = front_price_level(side);
    OME_ASSERT(price_level != nullptr);

    price_level->pop_front();
    if (!price_level->empty()) {
        return;
    }

    if (side == Side::Buy) {
        bids_.erase(bids_.begin());
    } else if (side == Side::Sell) {
        asks_.erase(asks_.begin());
    }
}

} // namespace ome