#pragma once

#include <concepts>
#include <cstddef>
#include <functional>

namespace ome {

template <typename, std::integral ValueType> class Identifier {
public:
    using value_type = ValueType;

    Identifier() = delete;

    explicit constexpr Identifier(ValueType id) noexcept : value_(id) {}

    [[nodiscard]] constexpr ValueType value() const noexcept {
        return value_;
    }

    constexpr bool operator==(const Identifier&) const = default;

private:
    ValueType value_;
};

} // namespace ome

template <typename Tag, std::integral ValueType> struct std::hash<ome::Identifier<Tag, ValueType>> {
    [[nodiscard]] std::size_t operator()(const ome::Identifier<Tag, ValueType>& id) const noexcept {
        return std::hash<ValueType>{}(id.value());
    }
};
