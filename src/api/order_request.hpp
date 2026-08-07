#pragma once

#include "core/side.hpp"
#include <cstdint>

namespace ome {

struct OrderRequest {
    std::uint64_t id;
    Side side;
    std::int64_t price;
    std::int64_t quantity;
};

} // namespace ome
