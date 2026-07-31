#include <core/order.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>

namespace {

using namespace ome;

Order make_order(std::int64_t quantity = 100) {
    return Order{OrderId{1}, Side::Buy, Price{50}, Quantity{quantity}};
}

// --- Construction -----------------------------------------------------------

TEST(OrderTest, ConstructionExposesEveryField) {
    const Order order{OrderId{7}, Side::Sell, Price{4250}, Quantity{30}};

    EXPECT_EQ(order.order_id(), OrderId{7});
    EXPECT_EQ(order.side(), Side::Sell);
    EXPECT_EQ(order.price(), Price{4250});
    EXPECT_EQ(order.original_quantity(), Quantity{30});
    EXPECT_EQ(order.remaining_quantity(), Quantity{30});
}

TEST(OrderTest, NewOrderIsNotFilled) {
    EXPECT_FALSE(make_order().is_filled());
}

TEST(OrderTest, RemainingStartsEqualToOriginal) {
    const Order order = make_order(73);

    EXPECT_EQ(order.remaining_quantity(), order.original_quantity());
}

// The book stores Orders by value in a std::list and hands copies back out of
// orders_at(), so copying must be cheap and must preserve fill state.
TEST(OrderTest, IsCopyable) {
    static_assert(std::is_copy_constructible_v<Order>);
    static_assert(std::is_copy_assignable_v<Order>);
    SUCCEED();
}

TEST(OrderTest, CopyPreservesPartialFillState) {
    Order original = make_order(100);
    original.reduce_quantity(Quantity{40});

    const Order copy = original;

    EXPECT_EQ(copy.order_id(), original.order_id());
    EXPECT_EQ(copy.original_quantity(), Quantity{100});
    EXPECT_EQ(copy.remaining_quantity(), Quantity{60});
    EXPECT_FALSE(copy.is_filled());
}

TEST(OrderTest, CopyIsIndependentOfItsSource) {
    Order original = make_order(100);
    Order copy = original;

    copy.reduce_quantity(Quantity{40});

    EXPECT_EQ(original.remaining_quantity(), Quantity{100});
    EXPECT_EQ(copy.remaining_quantity(), Quantity{60});
}

// --- Reducing quantity ------------------------------------------------------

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

TEST(OrderTest, SuccessiveReductionsAccumulate) {
    Order order = make_order(100);

    order.reduce_quantity(Quantity{30});
    order.reduce_quantity(Quantity{20});
    order.reduce_quantity(Quantity{50});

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

TEST(OrderTest, ExecutedPlusRemainingEqualsOriginal) {
    Order order = make_order(100);
    const Quantity executed{37};

    order.reduce_quantity(executed);

    EXPECT_EQ(order.remaining_quantity() + executed, order.original_quantity());
}

TEST(OrderTest, ReducingByZeroIsANoOp) {
    Order order = make_order(100);

    order.reduce_quantity(Quantity::zero());

    EXPECT_EQ(order.remaining_quantity(), Quantity{100});
    EXPECT_FALSE(order.is_filled());
}

// A filled order is removed from the book, but nothing about the type prevents
// a zero-quantity reduction afterwards -- and it must stay filled if one lands.
TEST(OrderTest, ReducingAFilledOrderByZeroKeepsItFilled) {
    Order order = make_order(10);
    order.reduce_quantity(Quantity{10});

    order.reduce_quantity(Quantity::zero());

    EXPECT_TRUE(order.is_filled());
}

// --- Identity is stable -----------------------------------------------------
//
// Price, side and id define the order's place in the book. If a fill could move
// any of them, price-time priority would not survive a partial fill.

TEST(OrderTest, FillsDoNotChangeIdSideOrPrice) {
    Order order{OrderId{9}, Side::Sell, Price{4250}, Quantity{100}};

    order.reduce_quantity(Quantity{40});

    EXPECT_EQ(order.order_id(), OrderId{9});
    EXPECT_EQ(order.side(), Side::Sell);
    EXPECT_EQ(order.price(), Price{4250});
}

TEST(OrderTest, BuyAndSellSidesAreDistinguished) {
    const Order buy{OrderId{1}, Side::Buy, Price{50}, Quantity{1}};
    const Order sell{OrderId{2}, Side::Sell, Price{50}, Quantity{1}};

    EXPECT_EQ(buy.side(), Side::Buy);
    EXPECT_EQ(sell.side(), Side::Sell);
    EXPECT_NE(buy.side(), sell.side());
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
