#include "price_level.hpp"

void PriceLevel::add_order(const Order &order) noexcept {
    orders_.emplace_back(order);
}