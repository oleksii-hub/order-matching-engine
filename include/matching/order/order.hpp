#ifndef ORDER_MATCHING_ENGINE_ORDER_HPP
#define ORDER_MATCHING_ENGINE_ORDER_HPP

#include "order_id.hpp"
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

    void reduce_quantity(Quantity quantity) noexcept {
        if (quantity < 0 || remaining_quantity_ == 0) {
            return;
        }

        if (remaining_quantity_ < quantity) {
            return;
        }

        remaining_quantity_ -= quantity;
    }

    [[nodiscard]] constexpr bool is_filled() const noexcept {
        return remaining_quantity_ == 0;
    }
};

#endif //ORDER_MATCHING_ENGINE_ORDER_HPP
