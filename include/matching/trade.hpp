#ifndef ORDER_MATCHING_ENGINE_TRADE_HPP
#define ORDER_MATCHING_ENGINE_TRADE_HPP

#include "order/order_id.hpp"
#include "price/price.hpp"
#include "quantity.hpp"
#include "sequence_number.hpp"
#include "trade_id.hpp"

struct Trade {
    TradeId trade_id_;
    OrderId bid_id_;
    OrderId ask_id_;
    Price price_;
    Quantity quantity_;
    SequenceNumber sequence_number_;
};

#endif //ORDER_MATCHING_ENGINE_TRADE_HPP
