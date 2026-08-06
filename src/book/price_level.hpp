#ifndef ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#define ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
#include <list>

#include "core/order.hpp"
#include "diagnostics/assert.hpp"

#include <vector>

namespace ome {

class PriceLevel {
public:
    using iterator = std::list<Order>::iterator;

    iterator add(const Order& order);
    void pop_front() noexcept;
    [[nodiscard]] Order& front() noexcept;
    [[nodiscard]] const Order& front() const noexcept;
    void erase(iterator it) noexcept;

    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] std::vector<Order> orders() const;

private:
    std::list<Order> orders_;
};

inline PriceLevel::iterator PriceLevel::add(const Order& order) {
    orders_.emplace_back(order);
    return std::prev(orders_.end());
}

inline void PriceLevel::erase(iterator it) noexcept {
    orders_.erase(it);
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

inline bool PriceLevel::empty() const noexcept {
    return orders_.empty();
}

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_PRICE_LEVEL_HPP
