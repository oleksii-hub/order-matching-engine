#pragma once

#include "core/order.hpp"
#include "diagnostics/assert.hpp"

#include <list>

namespace ome {

class PriceLevel {
public:
    using iterator = std::list<Order>::iterator;
    using const_iterator = std::list<Order>::const_iterator;

    iterator add(const Order& order) noexcept;
    void pop_front() noexcept;
    void erase(iterator it) noexcept;

    [[nodiscard]] const_iterator begin() const noexcept;
    [[nodiscard]] const_iterator end() const noexcept;

    [[nodiscard]] Order& front() noexcept;
    [[nodiscard]] const Order& front() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

private:
    std::list<Order> orders_;
};

inline PriceLevel::const_iterator PriceLevel::begin() const noexcept {
    return orders_.begin();
}

inline PriceLevel::const_iterator PriceLevel::end() const noexcept {
    return orders_.end();
}

inline PriceLevel::iterator PriceLevel::add(const Order& order) noexcept {
    return orders_.emplace(orders_.end(), order);
}

inline void PriceLevel::pop_front() noexcept {
    OME_ASSERT(!orders_.empty());

    orders_.pop_front();
}

inline void PriceLevel::erase(iterator it) noexcept {
    orders_.erase(it);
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
