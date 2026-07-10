#ifndef ORDER_MATCHING_ENGINE_IDENTIFIER_HPP
#define ORDER_MATCHING_ENGINE_IDENTIFIER_HPP

#include <compare>
#include <concepts>

template<typename Tag, std::integral ValueType, ValueType InvalidType>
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
        return value_ != InvalidType;
    }

    static constexpr Identifier invalid() noexcept {
        return InvalidType;
    }

    friend constexpr auto operator<=> (const Identifier&, const Identifier&) = default;
private:
    ValueType value_{ InvalidType };
};

#endif //ORDER_MATCHING_ENGINE_IDENTIFIER_HPP