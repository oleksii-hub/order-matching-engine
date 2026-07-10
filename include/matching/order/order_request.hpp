#ifndef ORDER_MATCHING_ENGINE_ORDERREQUEST_HPP
#define ORDER_MATCHING_ENGINE_ORDERREQUEST_HPP

#include "matching/side.hpp"
#include "order_id.hpp"
#include "matching/price/price.hpp"
#include "matching/quantity.hpp"

struct OrderRequest {
    OrderId id;
    Side side;
    Price price{};
    Quantity quantity{};
};

#endif //ORDER_MATCHING_ENGINE_ORDERREQUEST_HPP
