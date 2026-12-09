#pragma once

#include <cstdint>

namespace ome {

// Starts at 1 so a default-constructed TimeInForce is invalid.
enum class TimeInForce : std::uint8_t { GoodTillCancel = 1, ImmediateOrCancel = 2, FillOrKill = 3 };

} // namespace ome
