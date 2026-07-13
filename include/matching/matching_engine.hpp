#ifndef ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
#define ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP

#include "matching/order/order_book.hpp"

class MatchingEngine {
public:
    explicit MatchingEngine(OrderBook& order_book) noexcept
        : order_book_(order_book) {}

    std::expected<std::vector<Trade>, OrderError> submit(const OrderRequest& order);
private:
    OrderBook& order_book_;
};

#endif // ORDER_MATCHING_ENGINE_MATCHING_ENGINE_HPP
