#ifndef ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#define ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#include <map>
#include <optional>
#include <vector>
#include <expected>

#include "../../../src/book/price_level.hpp"
#include "../../../src/core/trade.hpp"
#include "matching/sequence_number.hpp"

struct OrderRequest;

enum class OrderError {
    invalidQuantity,
    invalidPrice,
    invalidId,
    duplicateId,
};

class OrderBook {
public:
    std::expected<std::vector<Trade>, OrderError> submit_order(const OrderRequest& order) noexcept;

    [[nodiscard]] Order* best_ask(Price price) noexcept;
    [[nodiscard]] Order* best_bid(Price price) noexcept;

    [[nodiscard]] std::vector<Order> bid_orders_at(Price price) const noexcept;
    [[nodiscard]] std::vector<Order> ask_orders_at(Price price) const noexcept;
private:
    static std::expected<void, OrderError> validate_order(const OrderRequest& order) noexcept;

    void match_bid(Order& order, std::vector<Trade>& trades) noexcept;
    void match_ask(Order& order, std::vector<Trade>& trades) noexcept;
    //void rest_order(Order order);

private:
    SequenceNumber next_sequence{1};
    std::map<Price, PriceLevel> bids_;
    std::map<Price, PriceLevel, std::greater<>> asks_;
};

inline std::vector<Order> OrderBook::bid_orders_at(Price price) const noexcept {
    if (const auto& bidIt = bids_.find(price);
        bidIt != bids_.end()) {
        return bidIt->second.get_orders();
    }

    return {};
}

inline std::vector<Order> OrderBook::ask_orders_at(Price price) const noexcept {
    if (const auto& askIt = asks_.find(price);
        askIt != asks_.end()) {
        return askIt->second.get_orders();
    }

    return {};
}

#endif //ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
