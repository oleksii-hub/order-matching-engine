#ifndef ORDER_MATCHING_ENGINE_RESTING_ORDER_HPP
#define ORDER_MATCHING_ENGINE_RESTING_ORDER_HPP

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"

namespace ome {

struct RestingOrder {
    OrderId  id;
    Price    price;
    Quantity remaining_quantity;
};

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_RESTING_ORDER_HPP
