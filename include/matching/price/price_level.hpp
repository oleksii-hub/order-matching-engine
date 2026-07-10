#ifndef ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#define ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#include <deque>

#include "matching/order/order.hpp"
#include "price.hpp"

class PriceLevel {
public:
    void add_order(const Order& order) noexcept;
    void pop_front() noexcept;
    Order& front() noexcept;
    Order& back() noexcept;
    const Order& front() const noexcept;
    const Order& back() const noexcept;

    [[nodiscard]] bool empty() const noexcept;

private:
    std::deque<Order> orders_;
};

inline void PriceLevel::pop_front() noexcept {
    orders_.pop_front();
}

inline Order &PriceLevel::front() noexcept {
    return orders_.front();
}

inline Order &PriceLevel::back() noexcept {
    return orders_.back();
}

inline bool PriceLevel::empty() const noexcept {
    return orders_.empty();
}

#endif //ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
