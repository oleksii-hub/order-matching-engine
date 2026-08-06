#ifndef ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP
#define ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP

#include <cstdint>
#include "core/side.hpp"

namespace ome {

struct OrderRequest {
    std::uint64_t id;
    Side side;
    std::int64_t price;
    std::int64_t quantity;
};

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_ORDER_REQUEST_HPP
