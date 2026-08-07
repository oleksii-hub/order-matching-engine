#pragma once

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"

namespace ome {

struct RestingOrder {
    OrderId id;
    Price price;
    Quantity remaining_quantity;
};

} // namespace ome
