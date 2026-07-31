#include <core/quantity.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <type_traits>

namespace {

using namespace ome;

constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();

// --- Construction -----------------------------------------------------------

TEST(QuantityTest, CreatesPositiveQuantity) {
    constexpr auto quantity = Quantity{42};

    EXPECT_EQ(quantity.value(), 42);
    EXPECT_TRUE(quantity.is_positive());
    EXPECT_FALSE(quantity.is_zero());
}

TEST(QuantityTest, CreatesZeroQuantity) {
    constexpr auto quantity = Quantity{0};

    EXPECT_EQ(quantity.value(), 0);
    EXPECT_TRUE(quantity.is_zero());
    EXPECT_FALSE(quantity.is_positive());
}

TEST(QuantityTest, DefaultConstructedIsZero) {
    constexpr Quantity quantity;

    EXPECT_EQ(quantity.value(), 0);
    EXPECT_TRUE(quantity.is_zero());
    EXPECT_FALSE(quantity.is_positive());
}

TEST(QuantityTest, ZeroFactoryCreatesZeroQuantity) {
    constexpr Quantity quantity = Quantity::zero();

    EXPECT_EQ(quantity.value(), 0);
    EXPECT_TRUE(quantity.is_zero());
}

TEST(QuantityTest, ZeroFactoryEqualsDefaultConstructed) {
    EXPECT_EQ(Quantity::zero(), Quantity{});
}

TEST(QuantityTest, HoldsLargestRepresentableValue) {
    const auto quantity = Quantity{int64_max};

    EXPECT_EQ(quantity.value(), int64_max);
    EXPECT_TRUE(quantity.is_positive());
}

// The engine must never use floating point for a monetary or size value.
TEST(QuantityTest, UnderlyingTypeIsSigned64BitInteger) {
    static_assert(std::is_same_v<Quantity::value_type, std::int64_t>);
    static_assert(std::is_integral_v<Quantity::value_type>);
    static_assert(!std::is_floating_point_v<Quantity::value_type>);
    SUCCEED();
}

// Quantity is a value type: copying it into and out of the book must cost no
// more than copying the integer it wraps.
TEST(QuantityTest, IsATrivialValueType) {
    static_assert(std::is_trivially_copyable_v<Quantity>);
    static_assert(sizeof(Quantity) == sizeof(std::int64_t));
    SUCCEED();
}

// --- Comparison -------------------------------------------------------------

TEST(QuantityTest, QuantitiesCanBeCompared) {
    constexpr auto smaller = Quantity{10};
    constexpr auto larger = Quantity{20};

    EXPECT_LT(smaller, larger);
    EXPECT_LE(smaller, larger);
    EXPECT_GT(larger, smaller);
    EXPECT_GE(larger, smaller);
    EXPECT_NE(smaller, larger);
}

TEST(QuantityTest, EqualValuesProduceEqualQuantities) {
    constexpr auto first = Quantity{10};
    constexpr auto second = Quantity{10};

    EXPECT_EQ(first, second);
    EXPECT_LE(first, second);
    EXPECT_GE(first, second);
    EXPECT_FALSE(first < second);
    EXPECT_FALSE(first > second);
}

TEST(QuantityTest, ZeroComparesBelowEveryPositiveQuantity) {
    EXPECT_LT(Quantity::zero(), Quantity{1});
    EXPECT_LT(Quantity::zero(), Quantity{int64_max});
}

TEST(QuantityTest, ComparisonIsAvailableAtCompileTime) {
    static_assert(Quantity{1} < Quantity{2});
    static_assert(Quantity{2} == Quantity{2});
    static_assert(Quantity::zero().is_zero());
    SUCCEED();
}

// --- Subtraction ------------------------------------------------------------

TEST(QuantityTest, SubtractsAnotherQuantity) {
    constexpr auto original = Quantity{100};
    constexpr auto filled = Quantity{40};

    constexpr Quantity remaining = original - filled;

    EXPECT_EQ(remaining.value(), 60);
}

TEST(QuantityTest, SubtractionCanProduceZero) {
    constexpr auto original = Quantity{100};
    constexpr auto filled = Quantity{100};

    constexpr Quantity remaining = original - filled;

    EXPECT_TRUE(remaining.is_zero());
}

TEST(QuantityTest, SubtractingZeroIsIdentity) {
    constexpr auto original = Quantity{100};

    EXPECT_EQ(original - Quantity::zero(), original);
}

TEST(QuantityTest, CompoundSubtractionMutatesInPlace) {
    auto remaining = Quantity{100};

    remaining -= Quantity{30};
    EXPECT_EQ(remaining.value(), 70);

    remaining -= Quantity{70};
    EXPECT_TRUE(remaining.is_zero());
}

TEST(QuantityTest, CompoundSubtractionReturnsReferenceToSelf) {
    auto remaining = Quantity{100};

    auto& result = (remaining -= Quantity{10});

    EXPECT_EQ(&result, &remaining);
    EXPECT_EQ(remaining.value(), 90);
}

TEST(QuantityTest, SubtractionDoesNotMutateItsOperands) {
    constexpr auto original = Quantity{100};
    constexpr auto filled = Quantity{40};

    static_cast<void>(original - filled);

    EXPECT_EQ(original.value(), 100);
    EXPECT_EQ(filled.value(), 40);
}

// --- Addition ---------------------------------------------------------------
//
// The suite had no addition cases at all, which is why the guard inside
// operator+= was never exercised. Note also that no production code path
// reaches operator+ today: if it stays in the public interface it must be
// correct, and if it has no caller it should not be in the interface.

TEST(QuantityTest, AddsAnotherQuantity) {
    constexpr auto first = Quantity{10};
    constexpr auto second = Quantity{5};

    const Quantity total = first + second;

    EXPECT_EQ(total.value(), 15);
}

TEST(QuantityTest, AddingZeroIsIdentity) {
    constexpr auto original = Quantity{100};

    EXPECT_EQ(original + Quantity::zero(), original);
    EXPECT_EQ(Quantity::zero() + original, original);
}

TEST(QuantityTest, AdditionIsCommutative) {
    EXPECT_EQ(Quantity{30} + Quantity{12}, Quantity{12} + Quantity{30});
}

TEST(QuantityTest, CompoundAdditionMutatesInPlace) {
    auto total = Quantity{10};

    total += Quantity{25};

    EXPECT_EQ(total.value(), 35);
}

TEST(QuantityTest, CompoundAdditionReturnsReferenceToSelf) {
    auto total = Quantity{10};

    auto& result = (total += Quantity{1});

    EXPECT_EQ(&result, &total);
    EXPECT_EQ(total.value(), 11);
}

TEST(QuantityTest, AdditionDoesNotMutateItsOperands) {
    constexpr auto first = Quantity{10};
    constexpr auto second = Quantity{5};

    static_cast<void>(first + second);

    EXPECT_EQ(first.value(), 10);
    EXPECT_EQ(second.value(), 5);
}

// A sum that only just fits must still be allowed: the guard exists to catch
// overflow, not to reject large-but-valid arithmetic.
TEST(QuantityTest, AddsUpToTheRepresentableMaximum) {
    const auto first = Quantity{int64_max - 1};
    const auto second = Quantity{1};

    const Quantity total = first + second;

    EXPECT_EQ(total.value(), int64_max);
}

// --- Fail-fast on internal invariant violations -----------------------------
//
// These pin the *mechanism* rather than a value: a violated internal invariant
// aborts instead of being silently tolerated. They apply only where asserts are
// compiled in, which is precisely the caveat -- see the boundary-contract tests
// for what must hold in a build where they are not.

#if OME_ASSERTS_ENABLED

TEST(QuantityDeathTest, SubtractingMoreThanAvailableAborts) {
    EXPECT_DEATH(
        {
            auto remaining = Quantity{10};
            remaining -= Quantity{11};
        },
        "OME_ASSERT failed");
}

TEST(QuantityDeathTest, NegativeConstructionAborts) {
    EXPECT_DEATH(
        {
            const Quantity negative{-1};
            static_cast<void>(negative);
        },
        "OME_ASSERT failed");
}

TEST(QuantityDeathTest, AdditionThatWouldOverflowAborts) {
    EXPECT_DEATH(
        {
            auto total = Quantity{int64_max};
            total += Quantity{1};
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
