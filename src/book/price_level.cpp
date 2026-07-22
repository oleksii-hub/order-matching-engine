#include "book/price_level.hpp"

namespace ome {

void PriceLevel::add_order(const Order &order) noexcept {
    orders_.emplace_back(order);
}

} // namespace ome