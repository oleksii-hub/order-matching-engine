#include "book/order_book.hpp"

#include "core/order.hpp"
#include "diagnostics/assert.hpp"

#include <algorithm>
#include <utility>

namespace ome {

namespace {

[[nodiscard]] constexpr OrderSnapshot order_snapshot(const Order& order) noexcept {
    return OrderSnapshot{.id = order.id(),
                         .side = order.side(),
                         .price = order.price(),
                         .original_quantity = order.original_quantity(),
                         .remaining_quantity = order.remaining_quantity()};
}

} // namespace

void OrderBook::add(const Order& order) noexcept {
    OME_ASSERT_MSG(!order.is_filled(), "a fully filled order must never rest");
    OME_ASSERT_MSG(!live_orders_.contains(order.id()),
                   "add() called with an id already in the book");

    PriceLevel& level = with_levels(
        order.side(), [&](auto& levels) noexcept -> PriceLevel& { return levels[order.price()]; });
    live_orders_.emplace(order.id(), level.add(order));
}

std::optional<Quantity> OrderBook::remove(OrderId order_id) noexcept {
    const auto it = live_orders_.find(order_id);
    if (it == live_orders_.end()) {
        return std::nullopt;
    }

    // Copied, not bound by reference: erasing from live_orders_ below
    // invalidates `it`, and the level still has to be reached afterwards.
    const auto order_it = it->second;
    const auto quantity = order_it->remaining_quantity();
    live_orders_.erase(it);

    with_levels(order_it->side(), [order_it](auto& levels) noexcept {
        const auto level_it = levels.find(order_it->price());
        OME_ASSERT(level_it != levels.end());
        level_it->second.erase(order_it);

        if (level_it->second.empty()) {
            levels.erase(level_it);
        }
    });

    return quantity;
}

void OrderBook::amend_in_place(OrderId original_id, const Order& replacement) noexcept {
    OME_ASSERT_MSG(!replacement.is_filled(), "a fully filled order must never rest");
    OME_ASSERT_MSG(!live_orders_.contains(replacement.id()),
                   "trying to replace order with id already in the book");

    auto node = live_orders_.extract(original_id);
    OME_ASSERT_MSG(!node.empty(), "trying to replace order that is not in the book");

    Order& order = *node.mapped();
    OME_ASSERT_MSG(replacement.side() == order.side() && replacement.price() == order.price(),
                   "an in-place amend keeps the order's side and price");
    OME_ASSERT_MSG(replacement.remaining_quantity() <= order.remaining_quantity(),
                   "an in-place amend may only keep or reduce quantity");
    order = replacement;

    node.key() = replacement.id();
    const auto result = live_orders_.insert(std::move(node));
    OME_ASSERT(result.inserted);
}

MakerFill OrderBook::fill_best(Side side, Quantity quantity) noexcept {
    OME_ASSERT_MSG(!quantity.is_zero(), "a zero fill would loop forever");
    auto* price_level = best_price_level(side);
    OME_ASSERT_MSG(price_level != nullptr, "fill_best on an empty side");

    Order& maker = price_level->front();
    const MakerFill fill{.maker_id = maker.id(),
                         .price = maker.price(),
                         .quantity = std::min(quantity, maker.remaining_quantity())};

    maker.reduce_quantity(fill.quantity);
    if (maker.is_filled()) {
        pop_best(side);
    }

    return fill;
}

std::optional<Price> OrderBook::best_price(Side side) const noexcept {
    if (const auto* price_level = best_price_level(side)) {
        return price_level->front().price();
    }

    return std::nullopt;
}

std::optional<OrderSnapshot> OrderBook::best_order(Side side) const noexcept {
    if (const auto* price_level = best_price_level(side)) {
        return order_snapshot(price_level->front());
    }

    return std::nullopt;
}

std::optional<OrderSnapshot> OrderBook::find(OrderId order_id) const noexcept {
    const auto it = live_orders_.find(order_id);
    if (it == live_orders_.end()) {
        return std::nullopt;
    }

    return order_snapshot(*it->second);
}

const PriceLevel* OrderBook::level_at(Side side, Price price) const noexcept {
    return with_levels(side, [price](const auto& levels) noexcept -> const PriceLevel* {
        const auto it = levels.find(price);
        return it == levels.end() ? nullptr : &it->second;
    });
}

void OrderBook::pop_best(Side side) noexcept {
    PriceLevel* price_level = best_price_level(side);
    OME_ASSERT(price_level != nullptr);

    live_orders_.erase(price_level->front().id());
    price_level->pop_front();
    if (!price_level->empty()) {
        return;
    }

    with_levels(side, [](auto& levels) noexcept { levels.erase(levels.begin()); });
}

} // namespace ome
