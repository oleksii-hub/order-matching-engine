#pragma once

#include <cstdint>
#include <limits>

namespace ome {

// Limits on what the engine accepts. Each is a real bound rather than the
// maximum of its type, so exceeding it is a rejection a caller can reach.

// Capped so that price times quantity -- an order's notional value -- fits in
// int64_t.
inline constexpr std::int64_t MaxQuantity = (std::int64_t{1} << 32) - 1;
inline constexpr std::int64_t MaxPrice = (std::int64_t{1} << 31) - 1;

// Capped so that the total quantity of every live order fits in int64_t.
inline constexpr std::int64_t MaxLiveOrders = 1'000'000;

static_assert(MaxQuantity > 0 && MaxPrice > 0 && MaxLiveOrders > 0);
static_assert(MaxPrice <= std::numeric_limits<std::int64_t>::max() / MaxQuantity,
              "price x quantity must fit in the notional type");
static_assert(MaxLiveOrders <= std::numeric_limits<std::int64_t>::max() / MaxQuantity,
              "the total quantity of all live orders must fit in int64_t");

} // namespace ome
