#include "book/price_level.hpp"

namespace ome {

std::vector<Order> PriceLevel::get_orders() const {
    return {orders_.begin(), orders_.end()};
}

} // namespace ome