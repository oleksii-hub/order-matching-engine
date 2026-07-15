#ifndef ORDER_MATCHING_ENGINE_ORDER_REQUEST_ID_HPP
#define ORDER_MATCHING_ENGINE_ORDER_REQUEST_ID_HPP
#include <cstdint>
#include "utils/identifier.hpp"

struct OrderIdTag;
using OrderId = Identifier<OrderIdTag, std::uint64_t, 0>;

#endif //ORDER_MATCHING_ENGINE_ORDER_REQUEST_ID_HPP
