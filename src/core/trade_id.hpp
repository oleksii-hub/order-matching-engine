#pragma once

#include "identifier.hpp"
#include <cstdint>

namespace ome {

struct TradeIdTag;
using TradeId = Identifier<TradeIdTag, std::uint64_t>;

static_assert(std::is_trivially_copyable_v<TradeId>);
static_assert(sizeof(TradeId) == sizeof(std::uint64_t));
static_assert(!std::is_convertible_v<std::uint64_t, TradeId>);
static_assert(!std::is_convertible_v<TradeId, std::uint64_t>);

} // namespace ome
