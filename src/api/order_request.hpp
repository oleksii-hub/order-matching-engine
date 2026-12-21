#pragma once

#include "core/order_type.hpp"
#include "core/side.hpp"
#include "core/time_in_force.hpp"

#include <cstdint>
#include <optional>

namespace ome {

struct OrderRequest {
    std::uint64_t id{};
    Side side{};
    std::optional<std::int64_t> price;
    std::int64_t quantity{};
    OrderType type = OrderType::Limit;
    std::optional<TimeInForce> time_in_force = std::nullopt;
};

} // namespace ome
