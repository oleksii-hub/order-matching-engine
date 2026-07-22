#ifndef ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
#define ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP

#include <vector>
#include <expected>

#include "utils/sequence_number.hpp"
#include "core/trade_id.hpp"

namespace ome {

class OrderBook;
struct Trade;
struct OrderRequest;
class Order;

enum class OrderError {
    InvalidQuantity,
    InvalidPrice,
    InvalidId,
    DuplicateId,
};

class MatchingEngine {
public:
    explicit MatchingEngine(OrderBook& order_book) noexcept
        : order_book_(order_book) {}

    std::expected<std::vector<Trade>, OrderError> submit(const OrderRequest& order) noexcept;
private:
    static std::expected<void, OrderError> validate(const OrderRequest& order) noexcept;

    void match(Order& order, std::vector<Trade>& trades) noexcept;

    OrderBook& order_book_;
    SequenceNumber next_sequence_{1};
    std::uint64_t next_trade_{1};
};

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
