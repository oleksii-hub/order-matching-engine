#ifndef ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
#define ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP

#include <vector>
#include <expected>

#include "utils/sequence_number.hpp"

class OrderBook;
struct Trade;
struct OrderRequest;
class Order;

enum class OrderError {
    invalidQuantity,
    invalidPrice,
    invalidId,
    duplicateId,
};

class MatchingEngine {
public:
    explicit MatchingEngine(OrderBook& order_book) noexcept
        : order_book_(order_book) {}

    std::expected<std::vector<Trade>, OrderError> submit(const OrderRequest& order) noexcept;
private:
    static std::expected<void, OrderError> validate(const OrderRequest& order) noexcept;

    void match(Order& order, std::vector<Trade>& trades) const noexcept;

    OrderBook& order_book_;
    SequenceNumber next_sequence{1};
};

#endif // ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
