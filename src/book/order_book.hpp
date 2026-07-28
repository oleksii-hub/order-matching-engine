#ifndef ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#define ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#include <map>
#include <optional>
#include <vector>
#include <expected>
#include <unordered_map>

#include "book/price_level.hpp"
#include "core/order.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "core/order_error.hpp"

namespace ome {

class OrderBook {
public:
    void add(const Order& order);
    std::expected<void, OrderError> cancel(OrderId order_id);
    [[nodiscard]] bool contains(OrderId order_id) const noexcept;
    [[nodiscard]] const Order* find(OrderId order_id) const noexcept;

    [[nodiscard]] std::optional<Price> best_ask_price() const noexcept;
    [[nodiscard]] std::optional<Price> best_bid_price() const noexcept;

    [[nodiscard]] const Order* front(Side side) const noexcept;

    void fill_front(Side side, Quantity quantity) noexcept;

    [[nodiscard]] std::vector<Order> orders_at(Side side, Price price) const;

    [[nodiscard]] bool is_empty(Side side) const noexcept;

private:
    struct OrderLocation {
        Side side;
        Price price;
        PriceLevel::iterator it;
    };

    auto* front_price_level(this auto& self, Side side) noexcept;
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

inline const Order* OrderBook::find(OrderId order_id) const noexcept {
    auto it = live_orders_.find(order_id);
    if (it == live_orders_.end()) {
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
