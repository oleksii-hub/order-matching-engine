#ifndef ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
#define ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP

#include <vector>
#include <expected>

#include "core/order_error.hpp"
#include "core/order_id.hpp"
#include "core/trade_id.hpp"

namespace ome {

class OrderBook;
struct Trade;
struct OrderRequest;
class Order;

class MatchingEngine {
public:
    explicit MatchingEngine(OrderBook& order_book) noexcept
        : order_book_(order_book) {}

    std::expected<std::vector<Trade>, OrderError> submit(const OrderRequest& order);
    [[nodiscard]] std::expected<void, OrderError> cancel(OrderId order_id);
private:
    void match(Order& order, std::vector<Trade>& trades);

    OrderBook& order_book_;
    TradeId::value_type next_trade_{1};
};

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
