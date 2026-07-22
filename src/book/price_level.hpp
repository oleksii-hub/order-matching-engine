#ifndef ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#define ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#include <deque>

#include "core/order.hpp"

#include <vector>

namespace ome {

class PriceLevel {
public:
    void add_order(const Order& order) noexcept;
    void pop_front() noexcept;
    [[nodiscard]] Order& front() noexcept;
    [[nodiscard]] Order& back() noexcept;
    [[nodiscard]] const Order& front() const noexcept;
    [[nodiscard]] const Order& back() const noexcept;

    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] std::vector<Order> get_orders() const noexcept;

private:
    std::deque<Order> orders_;
};

inline void PriceLevel::pop_front() noexcept {
    orders_.pop_front();
}

inline Order &PriceLevel::front() noexcept {
    return orders_.front();
}

inline const Order &PriceLevel::front() const  noexcept {
    return orders_.front();
}

inline Order &PriceLevel::back() noexcept {
    return orders_.back();
}

inline const Order &PriceLevel::back() const noexcept {
    return orders_.back();
}

inline bool PriceLevel::empty() const noexcept {
    return orders_.empty();
}

inline std::vector<Order> PriceLevel::get_orders() const noexcept {
    return {orders_.begin(), orders_.end()};
}

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
