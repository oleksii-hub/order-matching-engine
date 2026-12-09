#pragma once

#include "api/order_error.hpp"
#include "api/order_request.hpp"
#include "validation/validated_order.hpp"

#include <expected>

namespace ome {

// Checks only the request's own fields; rules that need engine state are the engine's.
// A class rather than a namespace so that ValidationKey can befriend it.
class OrderValidator {
public:
    [[nodiscard]] static std::expected<ValidatedOrder, OrderError>
    parse_submit(const OrderRequest& request) noexcept;

    [[nodiscard]] static std::expected<ValidatedLimit, OrderError>
    parse_replacement(const OrderRequest& request) noexcept;
};

} // namespace ome
