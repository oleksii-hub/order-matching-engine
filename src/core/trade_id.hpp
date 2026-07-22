#ifndef ORDER_MATCHING_ENGINE_TRADE_ID_HPP
#define ORDER_MATCHING_ENGINE_TRADE_ID_HPP
#include "utils/identifier.hpp"
#include <cstdint>

namespace ome {

struct TradeIdTag;
using TradeId = Identifier<TradeIdTag, std::uint64_t, 0>;

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_TRADE_ID_HPP
