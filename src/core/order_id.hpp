#pragma once

#include "core/identifier.hpp"

#include <cstdint>
#include <type_traits>

namespace ome {

struct OrderIdTag;
using OrderId = Identifier<OrderIdTag, std::uint64_t>;

static_assert(std::is_trivially_copyable_v<OrderId>);
static_assert(sizeof(OrderId) == sizeof(std::uint64_t));
static_assert(!std::is_convertible_v<std::uint64_t, OrderId>);
static_assert(!std::is_convertible_v<OrderId, std::uint64_t>);

} // namespace ome
