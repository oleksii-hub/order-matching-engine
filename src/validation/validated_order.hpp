#pragma once

#include "api/order_limits.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "core/time_in_force.hpp"
#include "diagnostics/assert.hpp"

#include <optional>
#include <type_traits>

namespace ome {

class OrderValidator;

class ValidationKey {
    // User-declared and private: otherwise ValidationKey is an aggregate and
    // `ValidationKey{}` compiles anywhere.
    ValidationKey() noexcept = default;
    friend class OrderValidator;
};

static_assert(!std::is_default_constructible_v<ValidationKey>,
              "only OrderValidator may create a ValidationKey");
static_assert(!std::is_aggregate_v<ValidationKey>);

class ValidatedOrder {
public:
    // Invariants, not validation: OrderValidator has already checked all of
    // these, and it is the only code that can reach this constructor.
    constexpr ValidatedOrder(ValidationKey, Side side, std::optional<Price> limit_price,
                             Quantity quantity, TimeInForce time_in_force) noexcept
        : side_(side), limit_price_(limit_price), quantity_(quantity),
          time_in_force_(time_in_force) {
        OME_ASSERT(quantity_.value() > 0 && quantity_.value() <= MaxQuantity);
        OME_ASSERT_MSG(limit_price_ || time_in_force_ != TimeInForce::GoodTillCancel,
                       "a market order can never rest, so it cannot be GTC");
        OME_ASSERT(!limit_price_ ||
                   (limit_price_->ticks() > 0 && limit_price_->ticks() <= MaxPrice));
        OME_ASSERT(side_ == Side::Buy || side_ == Side::Sell);
    }

    [[nodiscard]] constexpr Side side() const noexcept {
        return side_;
    }

    // Empty for a market order.
    [[nodiscard]] constexpr std::optional<Price> limit_price() const noexcept {
        return limit_price_;
    }

    [[nodiscard]] constexpr Quantity quantity() const noexcept {
        return quantity_;
    }

    [[nodiscard]] constexpr TimeInForce time_in_force() const noexcept {
        return time_in_force_;
    }

private:
    Side side_;
    std::optional<Price> limit_price_;
    Quantity quantity_;
    TimeInForce time_in_force_;
};

class ValidatedLimit {
public:
    constexpr ValidatedLimit(ValidationKey, Side side, Price price, Quantity quantity) noexcept
        : side_(side), price_(price), quantity_(quantity) {
        OME_ASSERT(quantity_.value() > 0 && quantity_.value() <= MaxQuantity);
        OME_ASSERT(price_.ticks() > 0 && price_.ticks() <= MaxPrice);
        OME_ASSERT(side_ == Side::Buy || side_ == Side::Sell);
    }

    [[nodiscard]] constexpr Side side() const noexcept {
        return side_;
    }

    [[nodiscard]] constexpr Price price() const noexcept {
        return price_;
    }

    [[nodiscard]] constexpr Quantity quantity() const noexcept {
        return quantity_;
    }

private:
    Side side_;
    Price price_;
    Quantity quantity_;
};

} // namespace ome
