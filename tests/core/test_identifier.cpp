#include <core/identifier.hpp>
#include <core/order_id.hpp>
#include <core/trade_id.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>
#include <unordered_map>

namespace {

using namespace ome;

// A strong typedef and nothing more. No reserved "invalid" value: absence is
// spelled std::optional everywhere it occurs, and a sentinel would collide with
// a client id.
TEST(IdentifierTest, WrapsItsValueAndComparesByIt) {
    constexpr OrderId id{42};

    EXPECT_EQ(id.value(), 42u);
    EXPECT_EQ(id, OrderId{42});
    EXPECT_NE(id, OrderId{43});
}

TEST(IdentifierTest, ZeroIsAnOrdinaryValue) {
    EXPECT_EQ(OrderId{0}.value(), 0u);
    EXPECT_NE(OrderId{0}, OrderId{1});
}

// There is no default id, so a half-built Order or Trade cannot compile.
TEST(IdentifierTest, HasNoDefaultValue) {
    static_assert(!std::is_default_constructible_v<OrderId>);
    static_assert(!std::is_default_constructible_v<TradeId>);
    SUCCEED();
}

// The point of the tag parameter: an OrderId must never be silently usable
// where a TradeId is expected. This needs both aliases in scope, so it cannot
// live as a static_assert beside either one.
TEST(IdentifierTest, DistinctTagsProduceDistinctTypes) {
    static_assert(!std::is_same_v<OrderId, TradeId>);
    static_assert(!std::is_convertible_v<OrderId, TradeId>);
    static_assert(!std::is_convertible_v<TradeId, OrderId>);
    SUCCEED();
}

// The book's live-order index is an unordered_map keyed on OrderId, so the
// std::hash specialisation is load-bearing, not decorative.
TEST(IdentifierTest, IsUsableAsAnUnorderedMapKey) {
    std::unordered_map<OrderId, int> by_id;
    by_id.emplace(OrderId{1}, 10);
    by_id.emplace(OrderId{2}, 20);

    ASSERT_TRUE(by_id.contains(OrderId{1}));
    EXPECT_EQ(by_id.at(OrderId{1}), 10);
    EXPECT_EQ(by_id.at(OrderId{2}), 20);
    EXPECT_FALSE(by_id.contains(OrderId{3}));
}

// A hash is free to collide, but one that dropped the value entirely would not
// be caught by the map test above until the index started losing orders.
TEST(IdentifierTest, HashMatchesTheUnderlyingValuesHash) {
    EXPECT_EQ(std::hash<OrderId>{}(OrderId{42}), std::hash<std::uint64_t>{}(42u));
}

} // namespace
