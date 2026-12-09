#include "validation/order_validator.hpp"

#include "api/order_limits.hpp"
#include "core/order_type.hpp"
#include "core/price.hpp"
#include "core/quantity.hpp"
#include "core/side.hpp"
#include "core/time_in_force.hpp"
#include "diagnostics/assert.hpp"

#include <cstdint>
#include <optional>

namespace ome {

namespace {

enum class Operation : std::uint8_t { Submit, Replace };

struct RequestFields {
    Side side;
    std::optional<Price> limit_price;
    Quantity quantity;
    TimeInForce time_in_force;
};

constexpr TimeInForce resolve_time_in_force(OrderType type,
                                            std::optional<TimeInForce> requested) noexcept {
    if (requested) {
        return *requested;
    }
    return type == OrderType::Market ? TimeInForce::ImmediateOrCancel : TimeInForce::GoodTillCancel;
}

constexpr bool is_known(Side side) noexcept {
    switch (side) {
        case Side::Buy:
        case Side::Sell: return true;
    }
    return false;
}

constexpr bool is_known(OrderType type) noexcept {
    switch (type) {
        case OrderType::Limit:
        case OrderType::Market: return true;
    }
    return false;
}

constexpr bool is_known(TimeInForce time_in_force) noexcept {
    switch (time_in_force) {
        case TimeInForce::GoodTillCancel:
        case TimeInForce::ImmediateOrCancel:
        case TimeInForce::FillOrKill: return true;
    }
    return false;
}

constexpr bool is_allowed(Operation operation, OrderType type, TimeInForce time_in_force) noexcept {
    const bool is_gtc = time_in_force == TimeInForce::GoodTillCancel;

    switch (operation) {
        case Operation::Submit: return type == OrderType::Limit || !is_gtc;
        case Operation::Replace: return type == OrderType::Limit && is_gtc;
    }
    return false;
}

std::expected<Side, OrderError> parse_side(Side side) noexcept {
    if (!is_known(side)) {
        return std::unexpected(OrderError::InvalidSide);
    }
    return side;
}

std::expected<TimeInForce, OrderError> parse_time_in_force(const OrderRequest& request,
                                                           Operation operation) noexcept {
    if (!is_known(request.type)) {
        return std::unexpected(OrderError::InvalidOrderTypeTimeInForce);
    }

    const TimeInForce time_in_force = resolve_time_in_force(request.type, request.time_in_force);
    if (!is_known(time_in_force) || !is_allowed(operation, request.type, time_in_force)) {
        return std::unexpected(OrderError::InvalidOrderTypeTimeInForce);
    }
    return time_in_force;
}

std::expected<void, OrderError> check_price_presence(const OrderRequest& request) noexcept {
    const bool is_market = request.type == OrderType::Market;
    if (is_market && request.price) {
        return std::unexpected(OrderError::MarketOrderCarriesPrice);
    }

    if (!is_market && !request.price) {
        return std::unexpected(OrderError::LimitOrderRequiresPrice);
    }

    return {};
}

std::expected<Quantity, OrderError> parse_quantity(std::int64_t quantity) noexcept {
    if (quantity <= 0) {
        return std::unexpected(OrderError::InvalidQuantity);
    }

    if (quantity > MaxQuantity) {
        return std::unexpected(OrderError::QuantityOutOfRange);
    }

    return Quantity{quantity};
}

std::expected<std::optional<Price>, OrderError>
parse_limit_price(std::optional<std::int64_t> ticks) noexcept {
    if (!ticks) {
        return std::nullopt;
    }

    if (*ticks <= 0) {
        return std::unexpected(OrderError::InvalidPrice);
    }

    if (*ticks > MaxPrice) {
        return std::unexpected(OrderError::PriceOutOfRange);
    }

    return Price{*ticks};
}

std::expected<RequestFields, OrderError> parse_fields(const OrderRequest& request,
                                                      Operation operation) noexcept {
    const auto side = parse_side(request.side);
    if (!side) {
        return std::unexpected(side.error());
    }

    const auto time_in_force = parse_time_in_force(request, operation);
    if (!time_in_force) {
        return std::unexpected(time_in_force.error());
    }

    if (const auto presence = check_price_presence(request); !presence) {
        return std::unexpected(presence.error());
    }

    const auto quantity = parse_quantity(request.quantity);
    if (!quantity) {
        return std::unexpected(quantity.error());
    }

    const auto limit_price = parse_limit_price(request.price);
    if (!limit_price) {
        return std::unexpected(limit_price.error());
    }

    return RequestFields{
        .side = *side,
        .limit_price = *limit_price,
        .quantity = *quantity,
        .time_in_force = *time_in_force,
    };
}

} // namespace

std::expected<ValidatedOrder, OrderError>
OrderValidator::parse_submit(const OrderRequest& request) noexcept {
    const auto fields = parse_fields(request, Operation::Submit);
    if (!fields) {
        return std::unexpected(fields.error());
    }

    return ValidatedOrder{ValidationKey{}, fields->side, fields->limit_price, fields->quantity,
                          fields->time_in_force};
}

std::expected<ValidatedLimit, OrderError>
OrderValidator::parse_replacement(const OrderRequest& request) noexcept {
    const auto fields = parse_fields(request, Operation::Replace);
    if (!fields) {
        return std::unexpected(fields.error());
    }

    OME_ASSERT(fields->limit_price.has_value());
    OME_ASSERT(fields->time_in_force == TimeInForce::GoodTillCancel);

    return ValidatedLimit{ValidationKey{}, fields->side, *fields->limit_price, fields->quantity};
}

} // namespace ome
