#ifndef ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP
#define ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP

#include "core/side.hpp"
#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"

namespace ome {

struct OrderRequest {
    OrderId id;
    Side side;
    Price price;
    Quantity quantity{};
};

static_assert(!std::is_default_constructible_v<OrderRequest>,
              "OrderRequest must always carry a price; no meaningful default");

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP
