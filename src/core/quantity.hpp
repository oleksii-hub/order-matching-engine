#ifndef ORDER_MATCHING_ENGINE_QUANTITY_HPP
#define ORDER_MATCHING_ENGINE_QUANTITY_HPP
#include <cstdint>
#include <compare>
#include <limits>
#include <type_traits>
#include "diagnostics/assert.hpp"

namespace ome {

class Quantity {
public:
    using value_type = std::int64_t;

    static constexpr Quantity zero() noexcept {
        return {};
    }

    constexpr Quantity() noexcept = default;

    explicit constexpr Quantity(std::int64_t v)
        : value_(v) {
        OME_ASSERT(value_ >= 0);
    }

    [[nodiscard]] constexpr std::int64_t value() const noexcept {
        return value_;
    }

    [[nodiscard]] constexpr bool is_zero() const noexcept {
        return value_ == 0;
    }

    [[nodiscard]] constexpr bool is_positive() const noexcept {
        return value_ > 0;
    }

    friend constexpr auto operator<=>(const Quantity&, const Quantity&) = default;

    constexpr Quantity& operator +=(const Quantity& other) noexcept {
        OME_ASSERT(value_ <= std::numeric_limits<value_type>::max() - other.value_);

        value_ += other.value_;
        return *this;
    }

    constexpr Quantity& operator -=(const Quantity& other) noexcept {
        OME_ASSERT(other.value_ <= value_);

        value_ -= other.value_;
        return *this;
    }

    friend constexpr Quantity operator +(Quantity lhs, const Quantity& rhs) noexcept {
        lhs += rhs;
        return lhs;
    }

    friend constexpr Quantity operator -(Quantity lhs, const Quantity& rhs) noexcept {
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

#endif //ORDER_MATCHING_ENGINE_QUANTITY_HPP
