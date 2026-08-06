#ifndef ORDER_MATCHING_ENGINE_PRICE_HPP
#define ORDER_MATCHING_ENGINE_PRICE_HPP

#include <compare>
#include <cstdint>
#include <type_traits>

namespace ome {

class Price {
public:
    explicit constexpr Price(std::int64_t ticks)
        : ticks_(ticks)
    {
    }

    friend constexpr auto operator<=>(const Price&, const Price&) = default;

    [[nodiscard]] constexpr std::int64_t ticks() const noexcept {
        return ticks_;
    }
private:
    std::int64_t ticks_;
};

static_assert(!std::is_floating_point_v<decltype(std::declval<Price>().ticks())>);
static_assert(std::is_trivially_copyable_v<Price>);
static_assert(sizeof(Price) == sizeof(std::int64_t));
static_assert(!std::is_convertible_v<std::int64_t, Price>,
              "a raw integer must not silently become a Price");

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_PRICE_HPP
