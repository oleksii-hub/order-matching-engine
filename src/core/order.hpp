#pragma once

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"

namespace ome {

class Order {
public:
    constexpr Order(OrderId id, Side side, Price price, Quantity quantity) noexcept
        : id_(id), side_(side), price_(price), original_quantity_(quantity),
          remaining_quantity_(quantity) {}

    constexpr void reduce_quantity(const Quantity quantity) noexcept {
        remaining_quantity_ -= quantity;
    }

    [[nodiscard]] constexpr OrderId id() const noexcept {
        return id_;
    }

    [[nodiscard]] constexpr Side side() const noexcept {
        return side_;
    }

    [[nodiscard]] constexpr Price price() const noexcept {
        return price_;
    }

    [[nodiscard]] constexpr Quantity original_quantity() const noexcept {
        return original_quantity_;
    }

    [[nodiscard]] constexpr Quantity remaining_quantity() const noexcept {
        return remaining_quantity_;
    }

    [[nodiscard]] constexpr bool is_filled() const noexcept {
        return remaining_quantity_.is_zero();
    }

private:
    OrderId id_;
    Side side_;
    Price price_;
    Quantity original_quantity_;
    Quantity remaining_quantity_;
};

} // namespace ome
