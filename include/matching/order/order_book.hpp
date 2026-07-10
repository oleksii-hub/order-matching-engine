#ifndef ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#define ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
#include <map>
#include <optional>
#include <vector>

#include "matching/trade.hpp"
#include "matching/sequence_number.hpp"
#include "matching/price/price_level.hpp"

struct OrderRequest;

class OrderBook {
public:
    std::vector<Trade> submit_order(OrderRequest order) noexcept;
    [[nodiscard]] std::optional<Order> best_ask(Price price) const noexcept;
    [[nodiscard]] std::optional<Order> best_bid(Price price) const noexcept;

private:
    void match_bid(Order& order, std::vector<Trade>& trades) noexcept;
    void match_ask(Order& order, std::vector<Trade>& trades) noexcept;
    void rest_order(Order order);

private:
    SequenceNumber next_sequence{1};
    std::map<Price, PriceLevel> bids_;
    std::map<Price, PriceLevel, std::greater<>> asks_;
};

#endif //ORDER_MATCHING_ENGINE_ORDER_BOOK_HPP
