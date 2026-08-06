#ifndef ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#define ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#include <map>
#include <optional>
#include <vector>
#include <unordered_map>

#include "book/price_level.hpp"
#include "core/order.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "core/resting_order.hpp"

namespace ome {

class OrderBook {
public:
    OrderBook() = default;
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) noexcept = default;
    OrderBook& operator=(OrderBook&&) noexcept = default;

    void add(const Order& order);
    std::optional<Quantity> remove(OrderId order_id);
    Quantity reduce_front(Side side, Quantity quantity);

    [[nodiscard]] bool contains(OrderId order_id) const noexcept;

    [[nodiscard]] std::optional<Price> best_ask_price() const noexcept;
    [[nodiscard]] std::optional<Price> best_bid_price() const noexcept;
    [[nodiscard]] std::vector<Price> level_prices(Side) const;

    [[nodiscard]] std::optional<RestingOrder> best_order(Side side) const noexcept;

    [[nodiscard]] std::vector<Order> orders_at(Side side, Price price) const;

    [[nodiscard]] bool is_empty(Side side) const noexcept;

private:
    struct OrderLocation {
        Side side;
        Price price;
        PriceLevel::iterator it;
    };

    auto* front_price_level(this auto& self, Side side) noexcept;
    [[nodiscard]] Order* find(this auto& self, OrderId order_id) noexcept;
    void pop_front(Side side) noexcept;

    std::map<Price, PriceLevel, std::greater<>> bids_;
    std::map<Price, PriceLevel, std::less<>> asks_;
    std::unordered_map<OrderId, OrderLocation> live_orders_;
};

inline bool OrderBook::is_empty(Side side) const noexcept {
    return side == Side::Buy ? bids_.empty() : asks_.empty();
}

inline bool OrderBook::contains(OrderId order_id) const noexcept {
    return live_orders_.contains(order_id);
}

Order* OrderBook::find(this auto& self, OrderId order_id) noexcept {
    const auto it = self.live_orders_.find(order_id);
    if (it == self.live_orders_.end()) {
        return nullptr;
    }

    return &(*it->second.it);
}

auto* OrderBook::front_price_level(this auto& self, Side side) noexcept {
    auto front = [](auto& levels) {
        return levels.empty() ? nullptr : &levels.begin()->second;
    };

    return side == Side::Buy ? front(self.bids_) : front(self.asks_);
}

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
