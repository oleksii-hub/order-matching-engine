#include "validation/order_validator.hpp"

namespace ome {

std::expected<void, OrderError> OrderValidator::validate(const OrderRequest& order) noexcept {
    if (order.quantity.is_zero()) {
        return std::unexpected(OrderError::InvalidQuantity);
    }

    if (order.price <= 0) {
        return std::unexpected(OrderError::InvalidPrice);
    }

    if (!order.id.is_valid()) {
        return std::unexpected(OrderError::InvalidId);
    }

    return {};
}

} // namespace ome
