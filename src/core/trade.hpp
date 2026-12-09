#pragma once

#include "core/order_id.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "core/trade_id.hpp"

namespace ome {

struct Trade {
    TradeId trade_id;
    OrderId maker_order_id;
    OrderId taker_order_id;
    Side aggressor_side;
    Price price;
    Quantity quantity;

    friend bool operator==(const Trade&, const Trade&) = default;
};

} // namespace ome
