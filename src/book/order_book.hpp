#pragma once

#include "api/order_snapshot.hpp"
#include "book/price_level.hpp"
#include "core/order.hpp"
#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace ome {

enum class LevelScan : std::uint8_t { Continue, Stop };

struct MakerFill {
    OrderId maker_id;
    Price price;
    Quantity quantity;
};

template <typename F>
concept LevelVisitor = std::is_nothrow_invocable_r_v<LevelScan, F&, Price, const PriceLevel&>;

class OrderBook {
public:
    OrderBook() noexcept = default;
    ~OrderBook() noexcept = default;
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) = delete;
    OrderBook& operator=(OrderBook&&) = delete;

    void add(const Order& order) noexcept;
    [[nodiscard]] std::optional<Quantity> remove(OrderId order_id) noexcept;
    void amend_in_place(OrderId original_id, const Order& replacement) noexcept;
    [[nodiscard]] MakerFill fill_best(Side side, Quantity quantity) noexcept;
    [[nodiscard]] std::optional<Price> best_price(Side side) const noexcept;
    [[nodiscard]] std::optional<OrderSnapshot> best_order(Side side) const noexcept;
    [[nodiscard]] std::optional<OrderSnapshot> find(OrderId order_id) const noexcept;
    [[nodiscard]] std::int64_t live_order_count() const noexcept;
    [[nodiscard]] const PriceLevel* level_at(Side side, Price price) const noexcept;

    // Best level first.
    template <LevelVisitor Visitor> void for_each_level(Side side, Visitor visit) const noexcept;

private:
    decltype(auto) with_levels(this auto& self, Side side, auto&& f) noexcept;
    auto* best_price_level(this auto& self, Side side) noexcept;
    void pop_best(Side side) noexcept;

    std::map<Price, PriceLevel, std::greater<>> bids_;
    std::map<Price, PriceLevel, std::less<>> asks_;
    std::unordered_map<OrderId, PriceLevel::iterator> live_orders_;
};

decltype(auto) OrderBook::with_levels(this auto& self, Side side, auto&& f) noexcept {
    return side == Side::Buy ? std::forward<decltype(f)>(f)(self.bids_)
                             : std::forward<decltype(f)>(f)(self.asks_);
}

auto* OrderBook::best_price_level(this auto& self, Side side) noexcept {
    return self.with_levels(side, [](auto& levels) noexcept {
        return levels.empty() ? nullptr : &levels.begin()->second;
    });
}

template <LevelVisitor Visitor>
void OrderBook::for_each_level(Side side, Visitor visit) const noexcept {
    with_levels(side, [&](const auto& levels) noexcept {
        for (const auto& [price, level] : levels) {
            if (visit(price, level) == LevelScan::Stop) {
                return;
            }
        }
    });
}

inline std::int64_t OrderBook::live_order_count() const noexcept {
    return static_cast<std::int64_t>(live_orders_.size());
}

} // namespace ome
