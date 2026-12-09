#include "inspection/book_inspection.hpp"

#include "book/price_level.hpp"

namespace ome {

bool is_empty(const OrderBook& book, Side side) noexcept {
    return !book.best_order(side).has_value();
}

bool contains(const OrderBook& book, OrderId order_id) noexcept {
    return book.find(order_id).has_value();
}

std::optional<Price> best_bid_price(const OrderBook& book) noexcept {
    if (const auto best = book.best_order(Side::Buy)) {
        return best->price;
    }

    return std::nullopt;
}

std::optional<Price> best_ask_price(const OrderBook& book) noexcept {
    if (const auto best = book.best_order(Side::Sell)) {
        return best->price;
    }

    return std::nullopt;
}

std::vector<Price> level_prices(const OrderBook& book, Side side) noexcept {
    std::vector<Price> prices;
    book.for_each_level(side, [&](Price price, const PriceLevel&) noexcept {
        prices.push_back(price);
        return LevelScan::Continue;
    });

    return prices;
}

std::vector<Order> orders_at(const OrderBook& book, Side side, Price price) noexcept {
    const PriceLevel* level = book.level_at(side, price);
    return level ? std::vector(level->begin(), level->end()) : std::vector<Order>{};
}

} // namespace ome
