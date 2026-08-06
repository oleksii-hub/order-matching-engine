#include <core/identifier.hpp>
#include <core/order_id.hpp>
#include <core/trade_id.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>
#include <unordered_map>

namespace {

using namespace ome;

TEST(IdentifierTest, DefaultConstructedReportsItselfInvalid) {
    constexpr OrderId default_constructed;

    EXPECT_FALSE(default_constructed.is_valid());
    EXPECT_EQ(default_constructed, OrderId::invalid());
    EXPECT_EQ(OrderId::invalid().value(), 0u);
    EXPECT_FALSE(OrderId{0}.is_valid());
    EXPECT_TRUE(OrderId{1}.is_valid());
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
