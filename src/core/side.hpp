#ifndef ORDER_MATCHING_ENGINE_SIDE_HPP
#define ORDER_MATCHING_ENGINE_SIDE_HPP

namespace ome {

enum class Side {
    Buy,
    Sell
};

[[nodiscard]] constexpr Side opposite(Side side) noexcept {
    return side == Side::Buy ? Side::Sell : Side::Buy;
}

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_SIDE_HPP
