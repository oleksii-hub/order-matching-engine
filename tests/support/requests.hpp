#pragma once

#include <api/order_request.hpp>
#include <api/replace_request.hpp>
#include <core/order_type.hpp>
#include <core/side.hpp>
#include <core/time_in_force.hpp>

#include <cstdint>
#include <optional>

// Request builders. Each spells out its time in force, so a test states which
// one it exercises rather than leaning on the caller-facing default.
namespace ome::test_support {

inline constexpr TimeInForce Gtc = TimeInForce::GoodTillCancel;
inline constexpr TimeInForce Ioc = TimeInForce::ImmediateOrCancel;
inline constexpr TimeInForce Fok = TimeInForce::FillOrKill;

[[nodiscard]] constexpr OrderRequest limit(std::uint64_t id, Side side, std::int64_t price,
                                           std::int64_t quantity, TimeInForce time_in_force) {
    return OrderRequest{.id = id,
                        .side = side,
                        .price = price,
                        .quantity = quantity,
                        .type = OrderType::Limit,
                        .time_in_force = time_in_force};
}

[[nodiscard]] constexpr OrderRequest market(std::uint64_t id, Side side, std::int64_t quantity,
                                            TimeInForce time_in_force) {
    return OrderRequest{.id = id,
                        .side = side,
                        .price = std::nullopt,
                        .quantity = quantity,
                        .type = OrderType::Market,
                        .time_in_force = time_in_force};
}

// A cancel/replace of `original` into a GTC limit order under `new_id`, with
// `quantity` as the new total order quantity.
[[nodiscard]] constexpr ReplaceRequest replace_of(std::uint64_t original, std::uint64_t new_id,
                                                  Side side, std::int64_t price,
                                                  std::int64_t quantity) {
    return ReplaceRequest{.original_id = original,
                          .replacement = limit(new_id, side, price, quantity, Gtc)};
}

} // namespace ome::test_support
