#pragma once

#include <cstdint>

namespace ome {

// In precedence order: a request that breaks several rules is rejected with the
// first. UnknownOrder is cancel-only and sits outside that order.
enum class OrderError : std::uint8_t {
    DuplicateId,
    UnknownOriginalOrder,
    InvalidSide,
    InvalidOrderTypeTimeInForce,
    LimitOrderRequiresPrice,
    MarketOrderCarriesPrice,
    InvalidQuantity,
    QuantityOutOfRange,
    InvalidPrice,
    PriceOutOfRange,
    SideChangeOnReplace,
    ReplaceQuantityBelowExecuted,
    LiveOrdersLimitExceeded,
    UnknownOrder
};

} // namespace ome
