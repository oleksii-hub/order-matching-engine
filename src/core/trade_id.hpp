#ifndef ORDER_MATCHING_ENGINE_TRADE_ID_HPP
#define ORDER_MATCHING_ENGINE_TRADE_ID_HPP
#include "utils/identifier.hpp"
#include <cstdint>

struct TradeIdTag;
using TradeId = Identifier<TradeIdTag, std::uint64_t, 0>;

#endif //ORDER_MATCHING_ENGINE_TRADE_ID_HPP
