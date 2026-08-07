#pragma once

#include <cstdint>
#include <expected>
#include <unordered_set>
#include <vector>

#include "api/order_error.hpp"
#include "api/order_request.hpp"
#include "api/submit_result.hpp"
#include "book/order_book.hpp"
#include "core/quantity.hpp"
#include "core/trade.hpp"
#include "core/trade_id.hpp"

namespace ome {

class MatchingEngine {
public:
    MatchingEngine() = default;
    MatchingEngine(const MatchingEngine&) = delete;
    MatchingEngine& operator=(const MatchingEngine&) = delete;
    MatchingEngine(MatchingEngine&&) noexcept = default;
    MatchingEngine& operator=(MatchingEngine&&) noexcept = default;

    [[nodiscard]] std::expected<SubmitResult, OrderError>
    submit(const OrderRequest& order) noexcept;
    [[nodiscard]] std::expected<Quantity, OrderError> cancel(std::uint64_t order_id) noexcept;

    [[nodiscard]] const OrderBook& book() const noexcept {
        return order_book_;
    }

private:
    void match(Order& order, std::vector<Trade>& trades);
    [[nodiscard]] static constexpr bool crosses(Side taker, Price taker_price,
                                                Price maker_price) noexcept;

    OrderBook order_book_;
    TradeId::value_type next_trade_{1};
    // Every id ever accepted, live or not. Never pruned
    std::unordered_set<OrderId> accepted_ids_;
};

constexpr bool MatchingEngine::crosses(Side taker, Price taker_price, Price maker_price) noexcept {
    return taker == Side::Buy ? taker_price >= maker_price : taker_price <= maker_price;
}

} // namespace ome
