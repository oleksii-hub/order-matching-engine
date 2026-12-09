#pragma once

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"

namespace ome {

struct OrderSnapshot {
    OrderId id;
    Side side;
    Price price;
    Quantity original_quantity;
    Quantity remaining_quantity;
};

} // namespace ome
