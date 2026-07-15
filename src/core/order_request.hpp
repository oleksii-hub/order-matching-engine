#ifndef ORDER_MATCHING_ENGINE_ORDERREQUEST_HPP
#define ORDER_MATCHING_ENGINE_ORDERREQUEST_HPP

#include "core/side.hpp"
#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"

struct OrderRequest {
    OrderId id;
    Side side;
    Price price{};
    Quantity quantity{};
};

#endif //ORDER_MATCHING_ENGINE_ORDERREQUEST_HPP
