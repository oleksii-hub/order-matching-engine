#include "book/order_book.hpp"

#include <ranges>

#include "core/order.hpp"

namespace ome {

void OrderBook::add(const Order& order) {
    OME_ASSERT_MSG(!order.is_filled(), "a fully filled order must never rest");
    OME_ASSERT(!live_orders_.contains(order.order_id()));

    PriceLevel::iterator it;
    if (order.side() == Side::Buy) {
        it = bids_[order.price()].add(order);
    } else {
        it = asks_[order.price()].add(order);
    }

    OrderLocation location{.side = order.side(), .price = order.price(), .it = it};

    const auto [_, inserted] = live_orders_.try_emplace(order.order_id(), location);
    OME_ASSERT_MSG(inserted, "add() called with an id already in the book");
}

std::optional<Quantity> OrderBook::remove(OrderId order_id) {
    auto erase_from = [](auto& levels, Price price, PriceLevel::iterator order_it) {
        const auto level_it = levels.find(price);
        OME_ASSERT(level_it != levels.end());
        level_it->second.erase(order_it);

        if (level_it->second.empty()) {
            levels.erase(level_it);
        }
    };

    const auto it = live_orders_.find(order_id);
    if (it == live_orders_.end()) {
        return std::nullopt;
    }

    // Copied, not bound by reference: erasing from live_orders_ below
    // invalidates `it`, and the level still has to be reached afterwards.
    const auto [side, price, order_it] = it->second;
    const auto quantity = order_it->remaining_quantity();
    live_orders_.erase(it);

    if (side == Side::Buy) {
        erase_from(bids_, price, order_it);
    } else {
        erase_from(asks_, price, order_it);
    }

    return quantity;
}

std::optional<Quantity> OrderBook::reduce_best(Side side, Quantity quantity) {
    auto* price_level = best_price_level(side);
    if (!price_level) {
        return std::nullopt;
    }

    price_level->front().reduce_quantity(quantity);
    const auto remaining_quantity = price_level->front().remaining_quantity();

    if (remaining_quantity.is_zero()) {
        pop_best(side);
    }

    return remaining_quantity;
}

std::optional<Price> OrderBook::best_bid_price() const noexcept {
    if (bids_.empty()) {
        return std::nullopt;
    }

    return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask_price() const noexcept {
    if (asks_.empty()) {
        return std::nullopt;
    }

    return asks_.begin()->first;
}

std::optional<RestingOrder> OrderBook::best_order(Side side) const noexcept {
    if (auto* price_level = best_price_level(side)) {
        return from_order(price_level->front());
    }

    return std::nullopt;
}

std::vector<Price> OrderBook::level_prices(Side side) const {
    std::vector<Price> prices;

    if (side == Side::Buy) {
        for (const auto price : bids_ | std::views::keys) {
            prices.push_back(price);
        }
    } else {
        for (const auto price : asks_ | std::views::keys) {
            prices.push_back(price);
        }
    }

    return prices;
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

std::optional<RestingOrder> OrderBook::find(OrderId order_id) const noexcept {
    const auto it = live_orders_.find(order_id);
    if (it == live_orders_.end()) {
        return std::nullopt;
    }

    return from_order(*it->second.it);
}

void OrderBook::pop_best(Side side) noexcept {
    PriceLevel* price_level = best_price_level(side);
    OME_ASSERT(price_level != nullptr);

    live_orders_.erase(price_level->front().order_id());
    price_level->pop_front();
    if (!price_level->empty()) {
        return;
    }

    if (side == Side::Buy) {
        bids_.erase(bids_.begin());
    } else {
        asks_.erase(asks_.begin());
    }
}

RestingOrder OrderBook::from_order(const Order& order) noexcept {
    return RestingOrder{.id = order.order_id(),
                        .price = order.price(),
                        .remaining_quantity = order.remaining_quantity()};
}

} // namespace ome
