#include <core/quantity.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

// Quantity is a thin wrapper over an integer. Only two things about it are
// worth a test: the arithmetic the engine actually performs on it, and the
// guards that fire when that arithmetic would go wrong.
//
// Representation -- integer, trivially copyable, not implicitly constructible
// -- is asserted in quantity.hpp itself. Comparison and assignment are
// compiler-generated; testing them tests the compiler.
namespace {

using namespace ome;

constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();

// --- Construction -----------------------------------------------------------

TEST(QuantityTest, CarriesItsValueAndReportsSign) {
    constexpr auto quantity = Quantity{42};

    EXPECT_EQ(quantity.value(), 42);
    EXPECT_TRUE(quantity.is_positive());
    EXPECT_FALSE(quantity.is_zero());
}

// Zero is reachable two ways and both must agree: a filled order's remainder is
// compared against zero on every match.
TEST(QuantityTest, ZeroIsZeroHoweverItIsMade) {
    constexpr Quantity default_constructed;

    EXPECT_TRUE(default_constructed.is_zero());
    EXPECT_FALSE(default_constructed.is_positive());
    EXPECT_EQ(Quantity::zero(), default_constructed);
}

// --- Subtraction: the operation every fill performs --------------------------

TEST(QuantityTest, SubtractionLeavesTheRemainder) {
    constexpr Quantity remaining = Quantity{100} - Quantity{40};

    EXPECT_EQ(remaining.value(), 60);
}

TEST(QuantityTest, SubtractingTheWholeRemainderProducesZero) {
    constexpr Quantity remaining = Quantity{100} - Quantity{100};

    EXPECT_TRUE(remaining.is_zero());
}

TEST(QuantityTest, CompoundSubtractionMutatesInPlace) {
    auto remaining = Quantity{100};

    remaining -= Quantity{30};
    EXPECT_EQ(remaining.value(), 70);

    remaining -= Quantity{70};
    EXPECT_TRUE(remaining.is_zero());
}

// --- Addition ---------------------------------------------------------------
//
// No engine path reaches operator+ today: nothing aggregates quantities, which
// is what lets spec 3.3 leave MaxQuantity at the type maximum. It is tested
// because it is public, not because it is used -- if it stays unused, the
// honest move is to delete it from the interface and delete these two with it.

TEST(QuantityTest, AddsAnotherQuantity) {
    EXPECT_EQ((Quantity{10} + Quantity{5}).value(), 15);
}

// A sum that only just fits must still be allowed: the guard exists to catch
// overflow, not to reject large-but-valid arithmetic.
TEST(QuantityTest, AddsUpToTheRepresentableMaximum) {
    const Quantity total = Quantity{int64_max - 1} + Quantity{1};

    EXPECT_EQ(total.value(), int64_max);
}

// --- Fail-fast on internal invariant violations -----------------------------
//
// These pin the *mechanism* rather than a value: a violated internal invariant
// aborts instead of being silently tolerated (spec 7.1). They apply only where
// asserts are compiled in -- see the boundary-contract tests for what must hold
// in a build where they are not.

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
