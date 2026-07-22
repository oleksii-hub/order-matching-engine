#include <core/quantity.hpp>

#include <gtest/gtest.h>

namespace matching {
namespace {

using namespace ome;

TEST(QuantityTest, CreatesPositiveQuantity)
{
    constexpr auto quantity = Quantity(42);

    EXPECT_EQ(quantity.value(), 42);
    EXPECT_TRUE(quantity.is_positive());
    EXPECT_FALSE(quantity.is_zero());
}

TEST(QuantityTest, CreatesZeroQuantity)
{
    constexpr auto quantity = Quantity{0};

    EXPECT_EQ(quantity.value(), 0);
    EXPECT_TRUE(quantity.is_zero());
    EXPECT_FALSE(quantity.is_positive());
}

TEST(QuantityTest, ZeroFactoryCreatesZeroQuantity)
{
    constexpr Quantity quantity = Quantity::zero();

    EXPECT_EQ(quantity.value(), 0);
    EXPECT_TRUE(quantity.is_zero());
}

TEST(QuantityTest, QuantitiesCanBeCompared)
{
    constexpr auto smaller = Quantity{10};
    constexpr auto larger = Quantity{20};

    EXPECT_LT(smaller, larger);
    EXPECT_GT(larger, smaller);
    EXPECT_NE(smaller, larger);
}

TEST(QuantityTest, EqualValuesProduceEqualQuantities)
{
    constexpr auto first = Quantity{10};
    constexpr auto second = Quantity{10};

    EXPECT_EQ(first, second);
}

TEST(QuantityTest, SubtractsAnotherQuantity)
{
    constexpr auto original = Quantity{100};
    constexpr auto filled = Quantity{40};

    constexpr Quantity remaining = original - filled;

    EXPECT_EQ(remaining.value(), 60);
}

TEST(QuantityTest, SubtractionCanProduceZero)
{
    constexpr auto original = Quantity{100};
    constexpr auto filled = Quantity{100};

    constexpr Quantity remaining = original - filled;

    EXPECT_TRUE(remaining.is_zero());
}

} // namespace
} // namespace matching