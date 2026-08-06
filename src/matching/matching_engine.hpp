#ifndef ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
#define ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP

#include <vector>
#include <expected>

#include "book/order_book.hpp"
#include "core/order_id.hpp"
#include "core/quantity.hpp"
#include "core/trade_id.hpp"

namespace ome {

struct Trade;
struct OrderRequest;
class Order;
enum class OrderError;

class MatchingEngine {
public:
    [[nodiscard]] std::expected<std::vector<Trade>, OrderError> submit(const OrderRequest& order);
    [[nodiscard]] std::expected<Quantity, OrderError> cancel(OrderId order_id);

    [[nodiscard]] const OrderBook& book() const noexcept {
        return order_book_;
    }

private:
    void match(Order& order, std::vector<Trade>& trades);
    [[nodiscard]] static constexpr bool crosses(Side taker, Price taker_price, Price maker_price) noexcept;

    OrderBook order_book_;
    TradeId::value_type next_trade_{1};
};

constexpr bool MatchingEngine::crosses(Side taker, Price taker_price, Price maker_price) noexcept {
    return taker == Side::Buy ? taker_price >= maker_price
                              : taker_price <= maker_price;
}

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
