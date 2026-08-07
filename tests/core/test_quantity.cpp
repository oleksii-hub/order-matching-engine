#include <core/quantity.hpp>

#include <gtest/gtest.h>

#include <cstdint>

// Quantity is a thin wrapper over an integer. Only two things about it are
// worth a test: the arithmetic the engine actually performs on it, and the
// guard that fires when that arithmetic would go wrong.
//
// Representation -- integer, trivially copyable, not implicitly constructible
// -- is asserted in quantity.hpp itself. Comparison and assignment are
// compiler-generated; testing them tests the compiler.
namespace {

using namespace ome;

// --- Construction -----------------------------------------------------------

TEST(QuantityTest, CarriesItsValue) {
    constexpr auto quantity = Quantity{42};

    EXPECT_EQ(quantity.value(), 42);
    EXPECT_FALSE(quantity.is_zero());
}

// Zero is reachable two ways and both must agree: a filled order's remainder is
// compared against zero on every match.
TEST(QuantityTest, ZeroIsZeroHoweverItIsMade) {
    constexpr Quantity default_constructed;

    EXPECT_TRUE(default_constructed.is_zero());
    EXPECT_EQ(Quantity::zero(), default_constructed);
    EXPECT_EQ(Quantity::zero().value(), 0);
}

// No positivity invariant, exactly as Price carries none: a submitted quantity
// is judged once, at the boundary. Add a guard here and the validator's must go.
TEST(QuantityTest, NonPositiveValuesAreRepresentable) {
    EXPECT_EQ(Quantity{0}.value(), 0);
    EXPECT_EQ(Quantity{-1}.value(), -1);
}

// --- Subtraction: the only arithmetic the engine performs -------------------
//
// There is deliberately no operator+. Every mutation is a fill or a cancel,
// both reductions, so a type that cannot grow makes "quantity is never created"
// unrepresentable rather than merely tested.

// Parameterised on T so an absent operator is a substitution failure rather
// than a hard error: a requires-expression only softens failures that come from
// template substitution.
template <typename T>
concept Addable = requires(T a, T b) { a + b; };
template <typename T>
concept CompoundAddable = requires(T a, T b) { a += b; };
template <typename T>
concept Subtractable = requires(T a, T b) { a - b; };

TEST(QuantityTest, SubtractsButCannotBeAddedTo) {
    static_assert(Subtractable<Quantity>, "the concepts below must be able to see an operator");
    static_assert(!Addable<Quantity>);
    static_assert(!CompoundAddable<Quantity>);
    SUCCEED();
}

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

// --- Fail-fast on internal invariant violations -----------------------------
//
// Pins the mechanism, not a value: a violated invariant aborts rather than being
// tolerated. With no guard in the constructor, operator-= is the only thing
// standing between the engine and a negative quantity, which is why it checks
// before subtracting -- the failing case must not itself overflow.

#if OME_ASSERTS_ENABLED

TEST(QuantityDeathTest, SubtractingMoreThanAvailableAborts) {
    EXPECT_DEATH(
        {
            auto remaining = Quantity{10};
            remaining -= Quantity{11};
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
