#ifndef ORDER_MATCHING_ENGINE_TRADE_HPP
#define ORDER_MATCHING_ENGINE_TRADE_HPP

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/trade_id.hpp"
#include "utils/sequence_number.hpp"

namespace ome {

struct Trade {
    TradeId trade_id;
    OrderId maker_order_id;
    OrderId taker_order_id;
    Price price;
    Quantity quantity;
};

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_TRADE_HPP
