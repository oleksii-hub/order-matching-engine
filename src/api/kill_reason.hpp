#pragma once

#include <cstdint>

namespace ome {

enum class KillReason : std::uint8_t { TimeInForce, Unfillable };

} // namespace ome
