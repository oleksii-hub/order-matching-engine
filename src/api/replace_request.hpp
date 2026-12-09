#pragma once

#include "api/order_request.hpp"

#include <cstdint>

namespace ome {

struct ReplaceRequest {
    std::uint64_t original_id{};
    OrderRequest replacement;
};

} // namespace ome
