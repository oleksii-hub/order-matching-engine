#include <book/price_level.hpp>
#include <core/order.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

// One price level: a FIFO queue of orders and nothing else. It knows no prices
// and no sides -- the book decides which level an order belongs to.
namespace {

using namespace ome;

Order order(std::uint64_t id, std::int64_t quantity = 10) {
    return Order{OrderId{id}, Side::Buy, Price{50}, Quantity{quantity}};
}

std::vector<OrderId> ids(const PriceLevel& level) {
    std::vector<OrderId> result;
    for (const auto& o : level.orders()) {
        result.push_back(o.order_id());
    }
    return result;
}

TEST(PriceLevelTest, ANewLevelIsEmpty) {
    const PriceLevel level;

    EXPECT_TRUE(level.empty());
    EXPECT_TRUE(level.orders().empty());
}

TEST(PriceLevelTest, AddedOrdersQueueInArrivalOrder) {
    PriceLevel level;
    level.add(order(1));
    level.add(order(3));
    level.add(order(2));

    EXPECT_FALSE(level.empty());
    EXPECT_EQ(ids(level), (std::vector{OrderId{1}, OrderId{3}, OrderId{2}}));
    EXPECT_EQ(level.front().order_id(), OrderId{1});
}

TEST(PriceLevelTest, AddReturnsAnIteratorToTheOrderItQueued) {
    PriceLevel level;
    level.add(order(1));
    const auto it = level.add(order(2));

    EXPECT_EQ(it->order_id(), OrderId{2});
}

TEST(PriceLevelTest, PopFrontRemovesTheEarliestArrival) {
    PriceLevel level;
    level.add(order(1));
    level.add(order(2));

    level.pop_front();

    EXPECT_EQ(ids(level), std::vector{OrderId{2}});
    EXPECT_EQ(level.front().order_id(), OrderId{2});
}

TEST(PriceLevelTest, PoppingTheOnlyOrderEmptiesTheLevel) {
    PriceLevel level;
    level.add(order(1));

    level.pop_front();

    EXPECT_TRUE(level.empty());
}

TEST(PriceLevelTest, EraseRemovesOneOrderAndKeepsTheRestInOrder) {
    PriceLevel level;
    level.add(order(1));
    const auto middle = level.add(order(2));
    level.add(order(3));

    level.erase(middle);

    EXPECT_EQ(ids(level), (std::vector{OrderId{1}, OrderId{3}}));
}

// Erasing must not move the other orders, so an iterator taken before the
// erase still names the same order afterwards.
TEST(PriceLevelTest, EraseLeavesOtherIteratorsValid) {
    PriceLevel level;
    const auto first = level.add(order(1));
    const auto middle = level.add(order(2));

    level.erase(middle);

    EXPECT_EQ(first->order_id(), OrderId{1});
    EXPECT_EQ(level.front().order_id(), OrderId{1});
}

// The level stores orders by value, so mutating through front() changes what is
// queued rather than a copy of it.
TEST(PriceLevelTest, FrontExposesTheQueuedOrderForMutation) {
    PriceLevel level;
    level.add(order(1, 100));

    level.front().reduce_quantity(Quantity{40});

    EXPECT_EQ(level.front().remaining_quantity(), Quantity{60});
    EXPECT_EQ(level.orders().front().remaining_quantity(), Quantity{60});
}

TEST(PriceLevelTest, OrdersCarriesFullOrderState) {
    PriceLevel level;
    level.add(Order{OrderId{5}, Side::Sell, Price{4250}, Quantity{80}});

    const auto snapshot = level.orders();

    ASSERT_EQ(snapshot.size(), 1u);
    EXPECT_EQ(snapshot.front().order_id(), OrderId{5});
    EXPECT_EQ(snapshot.front().side(), Side::Sell);
    EXPECT_EQ(snapshot.front().price(), Price{4250});
    EXPECT_EQ(snapshot.front().original_quantity(), Quantity{80});
    EXPECT_EQ(snapshot.front().remaining_quantity(), Quantity{80});
}

// orders() hands out copies: a caller cannot reach into the queue through it.
TEST(PriceLevelTest, OrdersReturnsACopy) {
    PriceLevel level;
    level.add(order(1, 100));

    auto snapshot = level.orders();
    snapshot.front().reduce_quantity(Quantity{100});

    EXPECT_EQ(level.front().remaining_quantity(), Quantity{100});
}

#if OME_ASSERTS_ENABLED

TEST(PriceLevelDeathTest, FrontOfAnEmptyLevelAborts) {
    EXPECT_DEATH(
        {
            const PriceLevel level;
            static_cast<void>(level.front());
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
