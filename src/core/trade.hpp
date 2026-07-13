#ifndef ORDER_MATCHING_ENGINE_TRADE_HPP
#define ORDER_MATCHING_ENGINE_TRADE_HPP

#include "../../include/matching/order/order_id.hpp"
#include "../../include/matching/price/price.hpp"
#include "../../include/matching/quantity.hpp"
#include "../../include/matching/sequence_number.hpp"
#include "../../include/matching/trade_id.hpp"

struct Trade {
    TradeId trade_id_;
    OrderId bid_id_;
    OrderId ask_id_;
    Price price_;
    Quantity quantity_;
    SequenceNumber sequence_number_;
};

#endif //ORDER_MATCHING_ENGINE_TRADE_HPP
