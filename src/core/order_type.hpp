#pragma once

#include <cstdint>

namespace ome {

// Starts at 1 so a default-constructed OrderType is invalid.
enum class OrderType : std::uint8_t { Limit = 1, Market = 2 };

} // namespace ome
