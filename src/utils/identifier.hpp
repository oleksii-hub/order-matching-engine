#ifndef ORDER_MATCHING_ENGINE_IDENTIFIER_HPP
#define ORDER_MATCHING_ENGINE_IDENTIFIER_HPP

#include <concepts>
#include <compare>

namespace ome {

template<typename, std::integral ValueType, ValueType InvalidValue>
class Identifier
{
public:
    using value_type = ValueType;

    constexpr Identifier() noexcept = default;
    explicit constexpr Identifier( ValueType id ) noexcept
        : value_( id ){}

    [[nodiscard]] constexpr ValueType value() const noexcept {
        return value_;
    }

    [[nodiscard]] constexpr bool is_valid() const noexcept {
        return value_ != InvalidValue;
    }

    static constexpr Identifier invalid() noexcept {
        return Identifier{InvalidValue};
    }

    friend constexpr auto operator<=> (const Identifier&, const Identifier&) = default;
private:
    ValueType value_{ InvalidValue };
};

} // namespace ome

#endif //ORDER_MATCHING_ENGINE_IDENTIFIER_HPP