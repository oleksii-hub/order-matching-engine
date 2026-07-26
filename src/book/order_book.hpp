#ifndef ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#define ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#include <map>
#include <optional>
#include <vector>

#include "book/price_level.hpp"
#include "core/order.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"

namespace ome {

class OrderBook {
public:
    void add_order(const Order& order);

    [[nodiscard]] std::optional<Price> best_ask_price() const noexcept;
    [[nodiscard]] std::optional<Price> best_bid_price() const noexcept;

    [[nodiscard]] const Order* front(Side side) const noexcept;

    void reduce_front(Side side, Quantity quantity) noexcept;
    void fill_front(Side side, Quantity quantity) noexcept;

    void pop_front(Side side) noexcept;

    [[nodiscard]] std::vector<Order> orders_at(Side side, Price price) const;

    [[nodiscard]] bool is_empty(Side side) const noexcept;

private:
    auto* front_price_level(this auto& self, Side side) noexcept;

    std::map<Price, PriceLevel, std::greater<>> bids_;
    std::map<Price, PriceLevel, std::less<>> asks_;
};

inline bool OrderBook::is_empty(Side side) const noexcept {
    return side == Side::Buy ? bids_.empty() : asks_.empty();
}

auto* OrderBook::front_price_level(this auto& self, Side side) noexcept {
    auto front = [](auto& levels) {
        return levels.empty() ? nullptr : &levels.begin()->second;
    };

    return side == Side::Buy ? front(self.bids_) : front(self.asks_);
}

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
