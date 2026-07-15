#ifndef ORDER_MATCHING_ENGINE_ORDER_HPP
#define ORDER_MATCHING_ENGINE_ORDER_HPP

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "utils/sequence_number.hpp"

struct Order {
    OrderId id_;
    Side side_;
    Price price_;
    const Quantity original_quantity_;
    Quantity remaining_quantity_;
    SequenceNumber sequence_number_;

    void reduce_quantity(const Quantity quantity) noexcept {
        if (quantity < Quantity::zero() || remaining_quantity_.is_zero()) {
            return;
        }

        if (remaining_quantity_ < quantity) {
            return;
        }

        remaining_quantity_ -= quantity;
    }

    [[nodiscard]] constexpr bool is_filled() const noexcept {
        return remaining_quantity_.is_zero();
    }
};

#endif //ORDER_MATCHING_ENGINE_ORDER_HPP
