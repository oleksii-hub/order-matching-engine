#pragma once

#include "book/order_book.hpp"
#include "core/order.hpp"
#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/side.hpp"

#include <optional>
#include <vector>

namespace ome {

// Read-only views of a book for tests and diagnostics, built only on its
// public interface.

[[nodiscard]] bool is_empty(const OrderBook& book, Side side) noexcept;
[[nodiscard]] bool contains(const OrderBook& book, OrderId order_id) noexcept;
[[nodiscard]] std::optional<Price> best_bid_price(const OrderBook& book) noexcept;
[[nodiscard]] std::optional<Price> best_ask_price(const OrderBook& book) noexcept;
[[nodiscard]] std::vector<Price> level_prices(const OrderBook& book, Side side) noexcept;
[[nodiscard]] std::vector<Order> orders_at(const OrderBook& book, Side side, Price price) noexcept;

} // namespace ome
