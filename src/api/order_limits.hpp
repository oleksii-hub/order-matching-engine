#pragma once

#include <cstdint>
#include <limits>

namespace ome {

// The accepted range for a submitted order. Chosen so their product -- an
// order's notional value -- still fits in int64_t: 9'223'372'030'412'324'865
// against a maximum of 9'223'372'036'854'775'807.

inline constexpr std::int64_t MaxQuantity = (std::int64_t{1} << 32) - 1; // 4'294'967'295
inline constexpr std::int64_t MaxPrice = (std::int64_t{1} << 31) - 1;    // 2'147'483'647

static_assert(MaxQuantity > 0 && MaxPrice > 0);
static_assert(MaxPrice <= std::numeric_limits<std::int64_t>::max() / MaxQuantity,
              "price x quantity must fit in the notional type");

} // namespace ome
