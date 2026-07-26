#ifndef ORDER_MATCHING_ENGINE_PRICE_HPP
#define ORDER_MATCHING_ENGINE_PRICE_HPP
#include <cstdint>
#include <compare>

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

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_PRICE_HPP
