#include <core/order_id.hpp>
#include <core/trade_id.hpp>
#include <utils/identifier.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>

namespace {

using namespace ome;

// --- The sentinel contract --------------------------------------------------
//
// OrderId and TradeId both reserve 0 as "invalid". That reservation is not free:
// it removes 0 from the client's usable id space, and it is the reason the
// engine can reject OrderError::InvalidId. Pin it so the choice stays visible.

TEST(IdentifierTest, DefaultConstructedIsInvalid) {
    constexpr OrderId id;

    EXPECT_FALSE(id.is_valid());
    EXPECT_EQ(id, OrderId::invalid());
}

TEST(IdentifierTest, InvalidFactoryMatchesTheReservedValue) {
    EXPECT_EQ(OrderId::invalid().value(), 0u);
    EXPECT_EQ(TradeId::invalid().value(), 0u);
}

TEST(IdentifierTest, ZeroIsTheOnlyInvalidValue) {
    EXPECT_FALSE(OrderId{0}.is_valid());
    EXPECT_TRUE(OrderId{1}.is_valid());
    EXPECT_TRUE(OrderId{std::numeric_limits<std::uint64_t>::max()}.is_valid());
}

TEST(IdentifierTest, StoresItsValueVerbatim) {
    constexpr OrderId id{12345};

    EXPECT_EQ(id.value(), 12345u);
}

// --- Equality ---------------------------------------------------------------

TEST(IdentifierTest, SameValueCompareEqual) {
    EXPECT_EQ(OrderId{7}, OrderId{7});
    EXPECT_FALSE(OrderId{7} != OrderId{7});
}

TEST(IdentifierTest, DifferentValuesCompareUnequal) {
    EXPECT_NE(OrderId{7}, OrderId{8});
    EXPECT_FALSE(OrderId{7} == OrderId{8});
}

TEST(IdentifierTest, EqualityIsAvailableAtCompileTime) {
    static_assert(OrderId{7} == OrderId{7});
    static_assert(OrderId{7} != OrderId{8});
    static_assert(!OrderId{}.is_valid());
    static_assert(OrderId{1}.is_valid());
    SUCCEED();
}

// --- Type safety ------------------------------------------------------------
//
// The point of the tag parameter: an OrderId must never be silently usable
// where a TradeId is expected, and a raw integer must never become either.

TEST(IdentifierTest, DistinctTagsProduceDistinctTypes) {
    static_assert(!std::is_same_v<OrderId, TradeId>);
    static_assert(!std::is_convertible_v<OrderId, TradeId>);
    static_assert(!std::is_convertible_v<TradeId, OrderId>);
    SUCCEED();
}

TEST(IdentifierTest, ConstructionFromRawIntegerIsExplicit) {
    static_assert(!std::is_convertible_v<std::uint64_t, OrderId>);
    static_assert(std::is_constructible_v<OrderId, std::uint64_t>);
    SUCCEED();
}

TEST(IdentifierTest, DoesNotImplicitlyConvertBackToItsInteger) {
    static_assert(!std::is_convertible_v<OrderId, std::uint64_t>);
    SUCCEED();
}

TEST(IdentifierTest, IsATrivialValueType) {
    static_assert(std::is_trivially_copyable_v<OrderId>);
    static_assert(sizeof(OrderId) == sizeof(std::uint64_t));
    SUCCEED();
}

TEST(IdentifierTest, ExposesItsUnderlyingType) {
    static_assert(std::is_same_v<OrderId::value_type, std::uint64_t>);
    SUCCEED();
}

// --- Hashing ----------------------------------------------------------------
//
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

TEST(IdentifierTest, EqualIdentifiersHashEqually) {
    const std::hash<OrderId> hasher;

    EXPECT_EQ(hasher(OrderId{42}), hasher(OrderId{42}));
}

TEST(IdentifierTest, HashMatchesTheUnderlyingValuesHash) {
    EXPECT_EQ(std::hash<OrderId>{}(OrderId{42}), std::hash<std::uint64_t>{}(42u));
}

// Not a correctness requirement -- a hash is free to collide -- but a collision
// here would mean the specialisation is dropping the value entirely.
TEST(IdentifierTest, DistinctIdentifiersSpreadAcrossHashBuckets) {
    std::unordered_set<std::size_t> hashes;
    const std::hash<OrderId> hasher;

    for (std::uint64_t value = 1; value <= 128; ++value) {
        hashes.insert(hasher(OrderId{value}));
    }

    EXPECT_EQ(hashes.size(), 128u);
}

TEST(IdentifierTest, HashIsNoexcept) {
    static_assert(noexcept(std::hash<OrderId>{}(OrderId{1})));
    SUCCEED();
}

} // namespace
