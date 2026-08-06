#include <core/price.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <map>

// Ordering is the whole reason Price exists as a type: the book keys its levels
// on it, and "best bid" / "best ask" are defined entirely by this comparison.
// That is what these tests cover.
//
// Representation -- integer, trivially copyable, explicit construction -- is
// asserted in price.hpp itself.
namespace {

using namespace ome;

TEST(PriceTest, StoresTicksVerbatim) {
    constexpr auto price = Price{4250};

    EXPECT_EQ(price.ticks(), 4250);
}

// Price deliberately carries *no* positivity invariant. Each validation rule
// belongs in exactly one place, and for price that place is the validator at
// the boundary (spec 7.3). This pins the division of responsibility -- if a
// guard is ever added here, the one in the validator must go.
TEST(PriceTest, NonPositiveTicksAreRepresentable) {
    EXPECT_EQ(Price{0}.ticks(), 0);
    EXPECT_EQ(Price{-1}.ticks(), -1);
}

TEST(PriceTest, ComparesByTickValue) {
    constexpr auto lower = Price{49};
    constexpr auto higher = Price{50};

    EXPECT_LT(lower, higher);
    EXPECT_EQ(higher, Price{50});
    EXPECT_NE(lower, higher);
}

// The book stores bids in std::greater<> order and asks in std::less<> order,
// both with a transparent comparator. Both must work on Price directly, or
// "best bid" and "best ask" name the wrong end of the book.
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
