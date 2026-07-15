#ifndef ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#define ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#include <map>
#include <optional>
#include <vector>

#include "book/price_level.hpp"
#include "core/price.hpp"
#include "core/side.hpp"

struct Order;
struct OrderRequest;

class OrderBook {
public:
    void add_order(const Order& order) noexcept;

    [[nodiscard]] std::optional<Price> best_ask_price() const noexcept;
    [[nodiscard]] std::optional<Price> best_bid_price() const noexcept;

    [[nodiscard]] Order* front(Side side) noexcept;

    void pop_front(Side side, Price price) noexcept;

    [[nodiscard]] std::vector<Order> bid_orders_at(Price price) const noexcept;
    [[nodiscard]] std::vector<Order> ask_orders_at(Price price) const noexcept;

    [[nodiscard]] bool is_empty(Side side) const noexcept;

private:
    std::map<Price, PriceLevel, std::greater<>> bids_;
    std::map<Price, PriceLevel> asks_;
};

inline bool OrderBook::is_empty(Side side) const noexcept {
    return side == Side::Bid ? bids_.empty() : asks_.empty();
}

#endif //ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
