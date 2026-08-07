#pragma once

#include "api/order_error.hpp"
#include "api/order_request.hpp"

#include <expected>

namespace ome {

[[nodiscard]] std::expected<void, OrderError>
validate_order_request(const OrderRequest& order) noexcept;

} // namespace ome
