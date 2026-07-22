#ifndef ORDER_MATCHING_ENGINE_ORDER_HPP
#define ORDER_MATCHING_ENGINE_ORDER_HPP

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "utils/sequence_number.hpp"
#include "utils/assert.hpp"

namespace ome {

class Order {
public:
    Order(OrderId id, Side side, Price price, Quantity quantity, SequenceNumber sequence_number)
        : id_(id), side_(side), price_(price), original_quantity_(quantity), remaining_quantity_(quantity), sequence_number_(sequence_number)
    {}

    void reduce_quantity(const Quantity quantity) noexcept {
        OME_ASSERT_MSG(quantity >= Quantity::zero(), "Quantity to reduce must be positive");
        OME_ASSERT_MSG(remaining_quantity_ >= quantity, "Remaining should be greater or equal to quantity");

        remaining_quantity_ -= quantity;
    }

    [[nodiscard]] constexpr bool is_filled() const noexcept {
        return remaining_quantity_.is_zero();
    }

    [[nodiscard]] constexpr Quantity original_quantity() const noexcept {
        return original_quantity_;
    }

    [[nodiscard]] constexpr Quantity remaining_quantity() const noexcept {
        return remaining_quantity_;
    }

    [[nodiscard]] constexpr SequenceNumber sequence_number() const noexcept {
        return sequence_number_;
    }

    [[nodiscard]] constexpr OrderId order_id() const noexcept {
        return id_;
    }

    [[nodiscard]] constexpr Price price() const noexcept {
        return price_;
    }

    [[nodiscard]] constexpr Side side() const noexcept {
        return side_;
    }

private:
    OrderId id_;
    Side side_;
    Price price_;
    Quantity original_quantity_;
    Quantity remaining_quantity_;
    SequenceNumber sequence_number_;
};

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_HPP
