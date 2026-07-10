#ifndef ORDER_MATCHING_ENGINE_PRICE_HPP
#define ORDER_MATCHING_ENGINE_PRICE_HPP
#include <cstdint>
#include <compare>

struct Price {
    std::int64_t ticks;

    friend constexpr auto operator<=>(const Price&, const Price&) = default;
};

#endif //ORDER_MATCHING_ENGINE_PRICE_HPP
