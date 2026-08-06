#ifndef ORDER_MATCHING_ENGINE_ORDER_ERROR_HPP
#define ORDER_MATCHING_ENGINE_ORDER_ERROR_HPP

namespace ome {

enum class OrderError {
    InvalidQuantity,
    InvalidPrice,
    DuplicateId,
    UnknownOrder
};

} // namespace ome

#endif // ORDER_MATCHING_ENGINE_ORDER_ERROR_HPP
