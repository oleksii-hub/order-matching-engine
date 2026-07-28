#include "book/order_book.hpp"

#include "core/order.hpp"

namespace ome {

void OrderBook::add(const Order& order) {
    OME_ASSERT(!live_orders_.contains(order.order_id()));

    PriceLevel::iterator it;
    if (order.side() == Side::Buy) {
        it = bids_[order.price()].add(order);
    } else {
        it = asks_[order.price()].add(order);
    }

    OrderLocation location {
        .side = order.side(),
        .price = order.price(),
        .it = it
    };

    live_orders_.try_emplace(order.order_id(), location);
}

std::expected<void, OrderError> OrderBook::cancel(OrderId order_id) {
    auto price_level = [](auto& levels, Price price) -> PriceLevel* {
        if (auto it = levels.find(price); it != levels.end()) {
            return &it->second;
        }

        return nullptr;
    };

    const auto it = live_orders_.find(order_id);
    if (it == live_orders_.end()) {
        return std::unexpected(OrderError::UnknownOrder);
    }

    const auto [side, price, order_it] = it->second;
    auto* level = side == Side::Buy ? price_level(bids_, price) : price_level(asks_, price);
    OME_ASSERT(level != nullptr);

    level->erase(order_it);
    live_orders_.erase(it);
    if (!level->empty()) {
        return {};
    }

    if (side == Side::Buy) {
        bids_.erase(price);
    } else {
        asks_.erase(price);
    }

    return {};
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
        if (const auto bid_it = bids_.find(price); bid_it != bids_.end()) {
            return bid_it->second.orders();
        }
    } else {
        if (const auto ask_it = asks_.find(price); ask_it != asks_.end()) {
            return ask_it->second.orders();
        }
    }

    return {};
}

void OrderBook::fill_front(Side side, Quantity quantity) noexcept {
    PriceLevel* price_level = front_price_level(side);
    OME_ASSERT(price_level != nullptr);

    auto& front_order = price_level->front();
    front_order.reduce_quantity(quantity);

    if (front_order.is_filled()) {
        pop_front(side);
    }
}

void OrderBook::pop_front(Side side) noexcept {
    PriceLevel* price_level = front_price_level(side);
    OME_ASSERT(price_level != nullptr);

    live_orders_.erase(price_level->front().order_id());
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