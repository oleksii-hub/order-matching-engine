#ifndef ORDER_MATCHING_ENGINE_QUANTITY_HPP
#define ORDER_MATCHING_ENGINE_QUANTITY_HPP
#include <cassert>
#include <cstdint>
#include <stdexcept>

class Quantity {
public:
    using value_type = std::int64_t;

    static constexpr Quantity zero() noexcept {
        return {};
    }

    constexpr Quantity() noexcept = default;

    explicit constexpr Quantity(std::int64_t v)
        : value_(v) {
        if (value_ < 0) {
            throw std::invalid_argument{"quantity cannot be negative"};
        }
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

    constexpr Quantity operator +=(const Quantity& other) noexcept {
        value_ += other.value_;
        return *this;
    }

    constexpr Quantity operator -=(const Quantity& other) noexcept {
        assert(other.value_ <= value_);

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

#endif //ORDER_MATCHING_ENGINE_QUANTITY_HPP
