#include <core/price.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <map>
#include <type_traits>

namespace {

using namespace ome;

constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();

// --- Representation ---------------------------------------------------------

TEST(PriceTest, StoresTicksVerbatim) {
    constexpr auto price = Price{4250};

    EXPECT_EQ(price.ticks(), 4250);
}

// Price is an integer count of the instrument's minor unit. Floating point is
// forbidden here -- it reintroduces rounding error into matching and settlement.
TEST(PriceTest, UnderlyingRepresentationIsAnInteger) {
    static_assert(std::is_same_v<decltype(std::declval<Price>().ticks()), std::int64_t>);
    static_assert(!std::is_floating_point_v<decltype(std::declval<Price>().ticks())>);
    SUCCEED();
}

TEST(PriceTest, ConstructionIsExplicit) {
    static_assert(!std::is_convertible_v<std::int64_t, Price>,
                  "a raw integer must not silently become a Price");
    static_assert(std::is_constructible_v<Price, std::int64_t>);
    SUCCEED();
}

TEST(PriceTest, IsATrivialValueType) {
    static_assert(std::is_trivially_copyable_v<Price>);
    static_assert(sizeof(Price) == sizeof(std::int64_t));
    SUCCEED();
}

TEST(PriceTest, SpansTheFullSignedRange) {
    EXPECT_EQ(Price{int64_max}.ticks(), int64_max);
    EXPECT_EQ(Price{int64_min}.ticks(), int64_min);
}

// Price deliberately carries *no* positivity invariant. Each validation rule
// belongs in exactly one place, and for price that place is OrderValidator.
// This test pins that division of responsibility -- if a guard is ever added
// here, the one in the validator must go.
TEST(PriceTest, NonPositiveTicksAreRepresentable) {
    EXPECT_EQ(Price{0}.ticks(), 0);
    EXPECT_EQ(Price{-1}.ticks(), -1);
}

// --- Ordering ---------------------------------------------------------------
//
// Ordering is the whole reason Price exists as a type: the book keys its levels
// on it, and "best bid" / "best ask" are defined by this comparison.

TEST(PriceTest, ComparesByTickValue) {
    constexpr auto lower = Price{49};
    constexpr auto higher = Price{50};

    EXPECT_LT(lower, higher);
    EXPECT_LE(lower, higher);
    EXPECT_GT(higher, lower);
    EXPECT_GE(higher, lower);
    EXPECT_NE(lower, higher);
}

TEST(PriceTest, EqualTicksCompareEqual) {
    constexpr auto first = Price{50};
    constexpr auto second = Price{50};

    EXPECT_EQ(first, second);
    EXPECT_LE(first, second);
    EXPECT_GE(first, second);
    EXPECT_FALSE(first < second);
    EXPECT_FALSE(first > second);
}

TEST(PriceTest, OrderingIsTotalAcrossZero) {
    EXPECT_LT(Price{-1}, Price{0});
    EXPECT_LT(Price{0}, Price{1});
    EXPECT_LT(Price{int64_min}, Price{int64_max});
}

TEST(PriceTest, ComparisonIsAvailableAtCompileTime) {
    static_assert(Price{49} < Price{50});
    static_assert(Price{50} == Price{50});
    static_assert(Price{51} > Price{50});
    SUCCEED();
}

// The book stores bids in std::greater<> order and asks in std::less<> order,
// both with a transparent comparator. Both must work on Price directly.
TEST(PriceTest, WorksAsAnAscendingMapKey) {
    const std::map<Price, int, std::less<>> asks{{Price{52}, 3}, {Price{50}, 1}, {Price{51}, 2}};

    EXPECT_EQ(asks.begin()->first, Price{50});
    EXPECT_EQ(std::prev(asks.end())->first, Price{52});
}

TEST(PriceTest, WorksAsADescendingMapKey) {
    const std::map<Price, int, std::greater<>> bids{{Price{48}, 1}, {Price{50}, 3}, {Price{49}, 2}};

    EXPECT_EQ(bids.begin()->first, Price{50});
    EXPECT_EQ(std::prev(bids.end())->first, Price{48});
}

} // namespace
