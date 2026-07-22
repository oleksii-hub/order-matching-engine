#ifndef ORDER_MATCHING_ENGINE_ORDER_ID_HPP
#define ORDER_MATCHING_ENGINE_ORDER_ID_HPP
#include <cstdint>
#include "utils/identifier.hpp"

namespace ome {

struct OrderIdTag;
using OrderId = Identifier<OrderIdTag, std::uint64_t, 0>;

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_ID_HPP
