#pragma once

#include "api/engine_config.hpp"
#include "api/order_error.hpp"
#include "api/order_request.hpp"
#include "api/order_snapshot.hpp"
#include "api/replace_request.hpp"
#include "api/replace_result.hpp"
#include "api/submit_result.hpp"
#include "book/order_book.hpp"
#include "core/order_id.hpp"
#include "core/quantity.hpp"
#include "core/trade.hpp"
#include "core/trade_id.hpp"

#include <cstdint>
#include <expected>
#include <unordered_set>
#include <vector>

namespace ome {

class IncomingOrder;

class MatchingEngine {
public:
    MatchingEngine() noexcept = default;
    explicit MatchingEngine(const EngineConfig& config) noexcept;
    ~MatchingEngine() noexcept = default;
    MatchingEngine(const MatchingEngine&) = delete;
    MatchingEngine& operator=(const MatchingEngine&) = delete;
    MatchingEngine(MatchingEngine&&) = delete;
    MatchingEngine& operator=(MatchingEngine&&) = delete;

    [[nodiscard]] std::expected<SubmitResult, OrderError>
    submit(const OrderRequest& request) noexcept;
    [[nodiscard]] std::expected<ReplaceResult, OrderError>
    replace(const ReplaceRequest& request) noexcept;
    [[nodiscard]] std::expected<Quantity, OrderError> cancel(std::uint64_t order_id) noexcept;

    [[nodiscard]] const OrderBook& book() const noexcept {
        return order_book_;
    }

private:
    struct SubmitPlan;
    struct ReplacePlan;

    [[nodiscard]] std::expected<SubmitPlan, OrderError>
    check_submit(const OrderRequest& request) const noexcept;
    [[nodiscard]] std::expected<ReplacePlan, OrderError>
    check_replace(const ReplaceRequest& request) const noexcept;

    [[nodiscard]] SubmitResult commit(const SubmitPlan& plan) noexcept;
    [[nodiscard]] ReplaceResult commit(const ReplacePlan& plan) noexcept;

    [[nodiscard]] SubmitResult execute(IncomingOrder order) noexcept;

    [[nodiscard]] bool would_rest(const IncomingOrder& order) const noexcept;
    [[nodiscard]] bool can_fill_completely(const IncomingOrder& order) const noexcept;

    [[nodiscard]] std::vector<Trade> sweep(IncomingOrder& order) noexcept;
    [[nodiscard]] SubmitResult dispose_remainder(const IncomingOrder& order,
                                                 std::vector<Trade> trades) noexcept;

    [[nodiscard]] SubmitResult replace_retaining_priority(const ReplacePlan& plan) noexcept;
    [[nodiscard]] SubmitResult cancel_and_resubmit(const ReplacePlan& plan) noexcept;

    OrderBook order_book_;
    EngineConfig config_;
    TradeId::value_type next_trade_{1};
    // Every id ever accepted, live or not. Never pruned.
    std::unordered_set<OrderId> accepted_ids_;
};

} // namespace ome
