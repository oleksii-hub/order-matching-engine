#ifndef ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
#define ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP

#include <vector>
#include <expected>

#include "utils/sequence_number.hpp"
#include "core/order_error.hpp"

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
private:
    void match(Order& order, std::vector<Trade>& trades);

    OrderBook& order_book_;
    std::uint64_t next_trade_{1};
};

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
