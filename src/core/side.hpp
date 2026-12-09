#pragma once

#include <cstdint>

namespace ome {

// Starts at 1 so a default-constructed Side is invalid.
enum class Side : std::uint8_t { Buy = 1, Sell = 2 };

[[nodiscard]] constexpr Side opposite(Side side) noexcept {
    return side == Side::Buy ? Side::Sell : Side::Buy;
}

} // namespace ome
