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
    std::int64_t price;
    std::int64_t quantity;
};

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP
