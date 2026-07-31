#include <book/price_level.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

using namespace ome;

Order make_order(std::uint64_t id, std::int64_t quantity = 10) {
    return Order{OrderId{id}, Side::Buy, Price{50}, Quantity{quantity}};
}

std::vector<OrderId> ids_of(const PriceLevel& level) {
    std::vector<OrderId> ids;
    for (const auto& order : level.orders()) {
        ids.push_back(order.order_id());
    }
    return ids;
}

// --- Empty state ------------------------------------------------------------

TEST(PriceLevelTest, NewLevelIsEmpty) {
    const PriceLevel level;

    EXPECT_TRUE(level.empty());
    EXPECT_TRUE(level.orders().empty());
}

TEST(PriceLevelTest, LevelIsNotEmptyAfterAdding) {
    PriceLevel level;

    level.add(make_order(1));

    EXPECT_FALSE(level.empty());
}

TEST(PriceLevelTest, LevelIsEmptyAgainAfterRemovingTheLastOrder) {
    PriceLevel level;
    level.add(make_order(1));

    level.pop_front();

    EXPECT_TRUE(level.empty());
    EXPECT_TRUE(level.orders().empty());
}

// --- FIFO ordering ----------------------------------------------------------

TEST(PriceLevelTest, OrdersAreReturnedInArrivalOrder) {
    PriceLevel level;
    level.add(make_order(1));
    level.add(make_order(2));
    level.add(make_order(3));

    EXPECT_EQ(ids_of(level), (std::vector{OrderId{1}, OrderId{2}, OrderId{3}}));
}

TEST(PriceLevelTest, FrontIsTheEarliestArrival) {
    PriceLevel level;
    level.add(make_order(1));
    level.add(make_order(2));

    EXPECT_EQ(level.front().order_id(), OrderId{1});
}

TEST(PriceLevelTest, NewArrivalsJoinTheBack) {
    PriceLevel level;
    level.add(make_order(1));
    level.add(make_order(2));

    level.add(make_order(3));

    EXPECT_EQ(level.orders().back().order_id(), OrderId{3});
    EXPECT_EQ(level.front().order_id(), OrderId{1});
}

TEST(PriceLevelTest, PopFrontConsumesFromTheFront) {
    PriceLevel level;
    level.add(make_order(1));
    level.add(make_order(2));
    level.add(make_order(3));

    level.pop_front();

    EXPECT_EQ(level.front().order_id(), OrderId{2});
    EXPECT_EQ(ids_of(level), (std::vector{OrderId{2}, OrderId{3}}));
}

TEST(PriceLevelTest, RepeatedPopFrontDrainsInArrivalOrder) {
    PriceLevel level;
    level.add(make_order(1));
    level.add(make_order(2));
    level.add(make_order(3));

    EXPECT_EQ(level.front().order_id(), OrderId{1});
    level.pop_front();
    EXPECT_EQ(level.front().order_id(), OrderId{2});
    level.pop_front();
    EXPECT_EQ(level.front().order_id(), OrderId{3});
    level.pop_front();
    EXPECT_TRUE(level.empty());
}

TEST(PriceLevelTest, ConstFrontSeesTheSameOrder) {
    PriceLevel level;
    level.add(make_order(1));
    level.add(make_order(2));

    const PriceLevel& const_level = level;

    EXPECT_EQ(const_level.front().order_id(), OrderId{1});
    EXPECT_EQ(&const_level.front(), &level.front());
}

// --- add() returns a usable handle ------------------------------------------
//
// The order book keys its live-order index on this iterator, so it must point
// at the order just added and must survive every later mutation of the level.

TEST(PriceLevelTest, AddReturnsAnIteratorToTheAddedOrder) {
    PriceLevel level;

    const auto it = level.add(make_order(7, 42));

    EXPECT_EQ(it->order_id(), OrderId{7});
    EXPECT_EQ(it->remaining_quantity(), Quantity{42});
}

TEST(PriceLevelTest, IteratorsSurviveLaterAdditions) {
    PriceLevel level;
    const auto first = level.add(make_order(1));

    level.add(make_order(2));
    level.add(make_order(3));

    EXPECT_EQ(first->order_id(), OrderId{1});
}

TEST(PriceLevelTest, IteratorsSurviveErasureOfOtherOrders) {
    PriceLevel level;
    const auto first = level.add(make_order(1));
    const auto second = level.add(make_order(2));
    const auto third = level.add(make_order(3));

    level.erase(second);

    EXPECT_EQ(first->order_id(), OrderId{1});
    EXPECT_EQ(third->order_id(), OrderId{3});
}

TEST(PriceLevelTest, IteratorsSurvivePopFrontOfAnEarlierOrder) {
    PriceLevel level;
    level.add(make_order(1));
    const auto second = level.add(make_order(2));

    level.pop_front();

    EXPECT_EQ(second->order_id(), OrderId{2});
    EXPECT_EQ(&*second, &level.front());
}

// --- erase() ----------------------------------------------------------------
//
// Cancelling must not disturb any other order's queue position.

TEST(PriceLevelTest, ErasingTheMiddleOrderPreservesTheRest) {
    PriceLevel level;
    level.add(make_order(1));
    const auto second = level.add(make_order(2));
    level.add(make_order(3));

    level.erase(second);

    EXPECT_EQ(ids_of(level), (std::vector{OrderId{1}, OrderId{3}}));
    EXPECT_EQ(level.front().order_id(), OrderId{1});
}

TEST(PriceLevelTest, ErasingTheFrontPromotesTheNextArrival) {
    PriceLevel level;
    const auto first = level.add(make_order(1));
    level.add(make_order(2));

    level.erase(first);

    EXPECT_EQ(level.front().order_id(), OrderId{2});
}

TEST(PriceLevelTest, ErasingTheBackPreservesTheFront) {
    PriceLevel level;
    level.add(make_order(1));
    const auto last = level.add(make_order(2));

    level.erase(last);

    EXPECT_EQ(ids_of(level), std::vector{OrderId{1}});
}

TEST(PriceLevelTest, ErasingTheOnlyOrderEmptiesTheLevel) {
    PriceLevel level;
    const auto only = level.add(make_order(1));

    level.erase(only);

    EXPECT_TRUE(level.empty());
}

// --- Mutation through front() ----------------------------------------------
//
// A partial fill mutates the resting order in place; the level must expose the
// same object, not a copy, or the fill would be lost.

TEST(PriceLevelTest, FrontIsMutableInPlace) {
    PriceLevel level;
    level.add(make_order(1, 100));

    level.front().reduce_quantity(Quantity{40});

    EXPECT_EQ(level.front().remaining_quantity(), Quantity{60});
    EXPECT_EQ(level.orders().front().remaining_quantity(), Quantity{60});
}

TEST(PriceLevelTest, PartialFillOfTheFrontDoesNotReorderTheQueue) {
    PriceLevel level;
    level.add(make_order(1, 100));
    level.add(make_order(2, 100));

    level.front().reduce_quantity(Quantity{90});

    EXPECT_EQ(ids_of(level), (std::vector{OrderId{1}, OrderId{2}}));
    EXPECT_EQ(level.front().order_id(), OrderId{1});
}

// --- orders() is a snapshot -------------------------------------------------

TEST(PriceLevelTest, OrdersReturnsACopyThatDoesNotAliasTheLevel) {
    PriceLevel level;
    level.add(make_order(1, 100));

    auto snapshot = level.orders();
    snapshot.front().reduce_quantity(Quantity{50});

    EXPECT_EQ(level.front().remaining_quantity(), Quantity{100});
}

TEST(PriceLevelTest, OrdersSnapshotCarriesFullOrderState) {
    PriceLevel level;
    level.add(Order{OrderId{5}, Side::Sell, Price{4250}, Quantity{80}});
    level.front().reduce_quantity(Quantity{30});

    const auto snapshot = level.orders();

    ASSERT_EQ(snapshot.size(), 1u);
    EXPECT_EQ(snapshot.front().order_id(), OrderId{5});
    EXPECT_EQ(snapshot.front().side(), Side::Sell);
    EXPECT_EQ(snapshot.front().price(), Price{4250});
    EXPECT_EQ(snapshot.front().original_quantity(), Quantity{80});
    EXPECT_EQ(snapshot.front().remaining_quantity(), Quantity{50});
}

// --- Fail-fast on internal invariant violations -----------------------------

#if OME_ASSERTS_ENABLED

TEST(PriceLevelDeathTest, FrontOfAnEmptyLevelAborts) {
    EXPECT_DEATH(
        {
            PriceLevel level;
            static_cast<void>(level.front().order_id());
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
