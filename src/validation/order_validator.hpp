#ifndef ORDER_MATCHING_ENGINE_ORDER_VALIDATOR_HPP
#define ORDER_MATCHING_ENGINE_ORDER_VALIDATOR_HPP
#include "api/order_error.hpp"
#include "api/order_request.hpp"

#include <expected>

namespace ome {

[[nodiscard]] std::expected<void, OrderError> validate(const OrderRequest& order) noexcept;

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_ORDER_VALIDATOR_HPP
