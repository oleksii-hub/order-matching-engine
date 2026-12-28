#pragma once

#include "order_flow.hpp"

#include <api/order_error.hpp>
#include <api/replace_result.hpp>
#include <api/submit_result.hpp>
#include <core/quantity.hpp>

#include <expected>

namespace ome::bench {

[[nodiscard]] bool is_expected(OperationKind kind,
                               const std::expected<SubmitResult, OrderError>& result) noexcept;
[[nodiscard]] bool is_expected(OperationKind kind,
                               const std::expected<ReplaceResult, OrderError>& result) noexcept;
[[nodiscard]] bool is_expected(OperationKind kind,
                               const std::expected<Quantity, OrderError>& result) noexcept;

} // namespace ome::bench
