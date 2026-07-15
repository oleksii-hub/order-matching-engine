#ifndef ORDER_MATCHING_ENGINE_TRADE_HPP
#define ORDER_MATCHING_ENGINE_TRADE_HPP

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/trade_id.hpp"
#include "utils/sequence_number.hpp"

struct Trade {
    TradeId trade_id_;
    OrderId maker_order_id_;
    OrderId taker_order_id_;
    Price price_;
    Quantity quantity_;
    SequenceNumber sequence_number_;
};

#endif //ORDER_MATCHING_ENGINE_TRADE_HPP
