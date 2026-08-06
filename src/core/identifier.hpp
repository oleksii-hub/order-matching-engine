#ifndef ORDER_MATCHING_ENGINE_IDENTIFIER_HPP
#define ORDER_MATCHING_ENGINE_IDENTIFIER_HPP

#include <concepts>
#include <functional>
#include <cstddef>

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
        return Identifier{ InvalidValue };
    }

    constexpr bool operator== (const Identifier&) const = default;
private:
    ValueType value_{ InvalidValue };
};

} // namespace ome

template <typename Tag, std::integral ValueType, ValueType InvalidValue>
struct std::hash<ome::Identifier<Tag, ValueType, InvalidValue>> {
    [[nodiscard]] std::size_t
    operator()(const ome::Identifier<Tag, ValueType, InvalidValue>& id) const noexcept {
        return std::hash<ValueType>{}(id.value());
    }
};

#endif //ORDER_MATCHING_ENGINE_IDENTIFIER_HPP