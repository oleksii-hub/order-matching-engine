#include <core/order.hpp>

#include <gtest/gtest.h>

#include <cstdint>

// Order has exactly one mutating operation, reduce_quantity, and everything
// interesting about the type is a consequence of it: the remainder shrinks, the
// original never moves, and identity survives a fill. Those three are what
// price-time priority and the conservation invariant rest on.
namespace {

using namespace ome;

Order make_order(std::int64_t quantity = 100) {
    return Order{OrderId{1}, Side::Buy, Price{50}, Quantity{quantity}};
}

TEST(OrderTest, ConstructionExposesEveryField) {
    const Order order{OrderId{7}, Side::Sell, Price{4250}, Quantity{30}};

    EXPECT_EQ(order.order_id(), OrderId{7});
    EXPECT_EQ(order.side(), Side::Sell);
    EXPECT_EQ(order.price(), Price{4250});
    EXPECT_EQ(order.original_quantity(), Quantity{30});
    EXPECT_EQ(order.remaining_quantity(), Quantity{30});
    EXPECT_FALSE(order.is_filled());
}

TEST(OrderTest, PartialReductionLeavesTheRemainder) {
    Order order = make_order(100);

    order.reduce_quantity(Quantity{40});

    EXPECT_EQ(order.remaining_quantity(), Quantity{60});
    EXPECT_FALSE(order.is_filled());
}

TEST(OrderTest, ReducingByTheFullRemainderFillsTheOrder) {
    Order order = make_order(100);

    order.reduce_quantity(Quantity{100});

    EXPECT_TRUE(order.remaining_quantity().is_zero());
    EXPECT_TRUE(order.is_filled());
}

// No quantity may be created or lost. The original must be immutable across
// every fill, because it is the only anchor a conservation check has.
TEST(OrderTest, OriginalQuantityIsUnchangedByFills) {
    Order order = make_order(100);

    order.reduce_quantity(Quantity{40});
    EXPECT_EQ(order.original_quantity(), Quantity{100});

    order.reduce_quantity(Quantity{60});
    EXPECT_EQ(order.original_quantity(), Quantity{100});
}

// Price, side and id define the order's place in the book. If a fill could move
// any of them, price-time priority would not survive a partial fill.
TEST(OrderTest, FillsDoNotChangeIdSideOrPrice) {
    Order order{OrderId{9}, Side::Sell, Price{4250}, Quantity{100}};

    order.reduce_quantity(Quantity{40});

    EXPECT_EQ(order.order_id(), OrderId{9});
    EXPECT_EQ(order.side(), Side::Sell);
    EXPECT_EQ(order.price(), Price{4250});
}

// The book stores Orders by value and hands copies back out of orders_at(), so
// a copy must carry fill state rather than resetting it.
TEST(OrderTest, CopyPreservesPartialFillState) {
    Order original = make_order(100);
    original.reduce_quantity(Quantity{40});

    const Order copy = original;

    EXPECT_EQ(copy.order_id(), original.order_id());
    EXPECT_EQ(copy.original_quantity(), Quantity{100});
    EXPECT_EQ(copy.remaining_quantity(), Quantity{60});
}

// --- Fail-fast on internal invariant violations -----------------------------

#if OME_ASSERTS_ENABLED

TEST(OrderDeathTest, ReducingBeyondTheRemainderAborts) {
    EXPECT_DEATH(
        {
            Order order = make_order(10);
            order.reduce_quantity(Quantity{11});
        },
        "OME_ASSERT failed");
}

TEST(OrderDeathTest, ReducingAFilledOrderAborts) {
    EXPECT_DEATH(
        {
            Order order = make_order(10);
            order.reduce_quantity(Quantity{10});
            order.reduce_quantity(Quantity{1});
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
