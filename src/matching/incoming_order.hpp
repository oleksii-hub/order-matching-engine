#pragma once

#include "core/order.hpp"
#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "core/time_in_force.hpp"
#include "diagnostics/assert.hpp"
#include "validation/validated_order.hpp"

#include <optional>

namespace ome {

class IncomingOrder {
public:
    constexpr IncomingOrder(OrderId id, const ValidatedOrder& order) noexcept
        : id_(id), side_(order.side()), limit_price_(order.limit_price()),
          original_quantity_(order.quantity()), remaining_quantity_(order.quantity()),
          time_in_force_(order.time_in_force()) {}

    // A replacement is created with its leaves quantity: the new total minus
    // what the original order already executed.
    constexpr IncomingOrder(OrderId id, const ValidatedLimit& order, Quantity leaves) noexcept
        : id_(id), side_(order.side()), limit_price_(order.price()), original_quantity_(leaves),
          remaining_quantity_(leaves), time_in_force_(TimeInForce::GoodTillCancel) {
        OME_ASSERT(!leaves.is_zero());
        OME_ASSERT(leaves <= order.quantity());
    }

    constexpr void reduce_quantity(const Quantity quantity) noexcept {
        remaining_quantity_ -= quantity;
    }

    [[nodiscard]] constexpr OrderId id() const noexcept {
        return id_;
    }

    [[nodiscard]] constexpr Side side() const noexcept {
        return side_;
    }

    // Empty for a market order.
    [[nodiscard]] constexpr std::optional<Price> limit_price() const noexcept {
        return limit_price_;
    }

    // The price an unfilled remainder rests at, or empty if it must be killed.
    // Only a GTC limit order rests; validation rejects a GTC market order.
    [[nodiscard]] constexpr std::optional<Price> resting_price() const noexcept {
        return time_in_force_ == TimeInForce::GoodTillCancel ? limit_price_ : std::nullopt;
    }

    // Keeps the submitted quantity as the original, so a later replace can tell
    // how much has already executed.
    [[nodiscard]] constexpr std::optional<Order> resting_order() const noexcept {
        const auto price = resting_price();
        if (!price) {
            return std::nullopt;
        }

        Order resting{id_, side_, *price, original_quantity_};
        resting.reduce_quantity(original_quantity_ - remaining_quantity_);
        return resting;
    }

    [[nodiscard]] constexpr Quantity original_quantity() const noexcept {
        return original_quantity_;
    }

    [[nodiscard]] constexpr Quantity remaining_quantity() const noexcept {
        return remaining_quantity_;
    }

    [[nodiscard]] constexpr TimeInForce time_in_force() const noexcept {
        return time_in_force_;
    }

    [[nodiscard]] constexpr bool is_filled() const noexcept {
        return remaining_quantity_.is_zero();
    }

    [[nodiscard]] constexpr bool has_traded() const noexcept {
        return remaining_quantity_ != original_quantity_;
    }

    [[nodiscard]] constexpr bool crosses(Price maker_price) const noexcept {
        if (!limit_price_) {
            return true;
        }

        return side_ == Side::Buy ? *limit_price_ >= maker_price : *limit_price_ <= maker_price;
    }

private:
    OrderId id_;
    Side side_;
    std::optional<Price> limit_price_;
    Quantity original_quantity_;
    Quantity remaining_quantity_;
    TimeInForce time_in_force_;
};

} // namespace ome
