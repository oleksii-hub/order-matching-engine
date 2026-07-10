#ifndef ORDER_MATCHING_ENGINE_QUANTITY_HPP
#define ORDER_MATCHING_ENGINE_QUANTITY_HPP
#include <cstdint>
#include <compare>

struct Quantity {
    std::int64_t value;

    friend constexpr auto operator<=>(const Quantity&, const Quantity&) = default;
};

#endif //ORDER_MATCHING_ENGINE_QUANTITY_HPP
