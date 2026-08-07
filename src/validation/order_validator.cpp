#include "validation/order_validator.hpp"
#include "api/order_limits.hpp"

namespace ome {

std::expected<void, OrderError> validate_order_request(const OrderRequest& order) noexcept {
    if (order.quantity <= 0) {
        return std::unexpected(OrderError::InvalidQuantity);
    }
    if (order.quantity > MaxQuantity) {
        return std::unexpected(OrderError::QuantityOutOfRange);
    }
    if (order.price <= 0) {
        return std::unexpected(OrderError::InvalidPrice);
    }
    if (order.price > MaxPrice) {
        return std::unexpected(OrderError::PriceOutOfRange);
    }

    return {};
}

} // namespace ome
