#pragma once

#include "api/order_limits.hpp"

#include <cstdint>

namespace ome {

struct EngineConfig {
    // At most MaxLiveOrders, which stays the ceiling whatever is configured.
    std::int64_t max_live_orders = MaxLiveOrders;
};

} // namespace ome
