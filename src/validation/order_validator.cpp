#include "validation/order_validator.hpp"

namespace ome {

std::expected<void, OrderError> validate(const OrderRequest& order) noexcept {
    if (order.quantity <= 0) {
        return std::unexpected(OrderError::InvalidQuantity);
    }

    if (order.price <= 0) {
        return std::unexpected(OrderError::InvalidPrice);
    }

    return {};
}

} // namespace ome
