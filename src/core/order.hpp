#ifndef ORDER_MATCHING_ENGINE_ORDER_HPP
#define ORDER_MATCHING_ENGINE_ORDER_HPP

#include "../../include/matching/order/order_id.hpp"
#include "matching/price/price.hpp"
#include "matching/quantity.hpp"
#include "matching/sequence_number.hpp"
#include "matching/side.hpp"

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
