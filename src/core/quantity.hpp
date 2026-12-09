#pragma once

#include "diagnostics/assert.hpp"

#include <compare>
#include <cstdint>
#include <type_traits>

namespace ome {

class Quantity {
public:
    using value_type = std::int64_t;

    constexpr Quantity() noexcept = default;

    explicit constexpr Quantity(std::int64_t v) noexcept : value_(v) {}

    [[nodiscard]] static constexpr Quantity zero() noexcept {
        return {};
    }

    [[nodiscard]] constexpr std::int64_t value() const noexcept {
        return value_;
    }

    [[nodiscard]] constexpr bool is_zero() const noexcept {
        return value_ == 0;
    }

    friend constexpr auto operator<=>(const Quantity&, const Quantity&) = default;

    constexpr Quantity& operator-=(const Quantity& other) noexcept {
        OME_ASSERT_MSG(other.value_ <= value_, "cannot subtract more than remains");

        value_ -= other.value_;
        return *this;
    }

    friend constexpr Quantity operator-(Quantity lhs, const Quantity& rhs) noexcept {
        lhs -= rhs;
        return lhs;
    }

private:
    value_type value_{0};
};

static_assert(!std::is_floating_point_v<Quantity::value_type>);
static_assert(std::is_integral_v<Quantity::value_type>);
static_assert(std::is_trivially_copyable_v<Quantity>);
static_assert(sizeof(Quantity) == sizeof(std::int64_t));
static_assert(!std::is_convertible_v<std::int64_t, Quantity>,
              "a raw integer must not silently become a Quantity");

} // namespace ome
