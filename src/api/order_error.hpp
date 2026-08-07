#pragma once

namespace ome {

enum class OrderError {
    InvalidQuantity,
    QuantityOutOfRange,
    InvalidPrice,
    PriceOutOfRange,
    DuplicateId,
    UnknownOrder
};

} // namespace ome
