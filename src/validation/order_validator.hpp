#ifndef ORDER_MATCHING_ENGINE_ORDER_VALIDATOR_HPP
#define ORDER_MATCHING_ENGINE_ORDER_VALIDATOR_HPP
#include "core/order_request.hpp"
#include "core/order_error.hpp"

#include <expected>

namespace ome {

struct OrderValidator {
    static std::expected<void, OrderError> validate(const OrderRequest& order) noexcept;
};

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_ORDER_VALIDATOR_HPP
