#ifndef ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#define ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#include <deque>

#include "core/order.hpp"

#include <vector>

namespace ome {

class PriceLevel {
public:
    void add_order(const Order& order);
    void pop_front() noexcept;
    [[nodiscard]] Order& front() noexcept;
    [[nodiscard]] Order& back() noexcept;
    [[nodiscard]] const Order& front() const noexcept;
    [[nodiscard]] const Order& back() const noexcept;

    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] std::vector<Order> get_orders() const;

private:
    std::deque<Order> orders_;
};

inline void PriceLevel::add_order(const Order& order) {
    orders_.emplace_back(order);
}

inline void PriceLevel::pop_front() noexcept {
    orders_.pop_front();
}

inline Order& PriceLevel::front() noexcept {
    OME_ASSERT(!orders_.empty());

    return orders_.front();
}

inline const Order& PriceLevel::front() const noexcept {
    OME_ASSERT(!orders_.empty());

    return orders_.front();
}

inline Order& PriceLevel::back() noexcept {
    OME_ASSERT(!orders_.empty());

    return orders_.back();
}

inline const Order& PriceLevel::back() const noexcept {
    OME_ASSERT(!orders_.empty());

    return orders_.back();
}

inline bool PriceLevel::empty() const noexcept {
    return orders_.empty();
}

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
