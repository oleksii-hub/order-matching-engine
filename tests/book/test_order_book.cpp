#include <book/order_book.hpp>
#include <core/order.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

using namespace ome;

Order bid(std::uint64_t id, std::int64_t price, std::int64_t quantity = 10) {
    return Order{OrderId{id}, Side::Buy, Price{price}, Quantity{quantity}};
}

Order ask(std::uint64_t id, std::int64_t price, std::int64_t quantity = 10) {
    return Order{OrderId{id}, Side::Sell, Price{price}, Quantity{quantity}};
}

std::vector<OrderId> ids_at(const OrderBook& book, Side side, std::int64_t price) {
    std::vector<OrderId> ids;
    for (const auto& order : book.orders_at(side, Price{price})) {
        ids.push_back(order.order_id());
    }
    return ids;
}

// ===========================================================================
// Best price
// ===========================================================================

TEST(OrderBookTest, BidBook_AddSingleOrder_BestPriceIsOrderPrice) {
    OrderBook book;

    book.add(bid(1, 50));

    ASSERT_TRUE(book.best_bid_price().has_value());
    EXPECT_EQ(*book.best_bid_price(), Price{50});
    EXPECT_FALSE(book.best_ask_price().has_value());
}

TEST(OrderBookTest, AskBook_AddSingleOrder_BestPriceIsOrderPrice) {
    OrderBook book;

    book.add(ask(1, 50));

    ASSERT_TRUE(book.best_ask_price().has_value());
    EXPECT_EQ(*book.best_ask_price(), Price{50});
    EXPECT_FALSE(book.best_bid_price().has_value());
}

TEST(OrderBookTest, EmptyBook_BestPricesAreNullopt) {
    const OrderBook book;

    EXPECT_FALSE(book.best_bid_price().has_value());
    EXPECT_FALSE(book.best_ask_price().has_value());
}

TEST(OrderBookTest, BidBook_BestPriceIsTheHighest) {
    OrderBook book;

    book.add(bid(1, 50));
    book.add(bid(2, 48));
    book.add(bid(3, 49));

    EXPECT_EQ(*book.best_bid_price(), Price{50});
}

TEST(OrderBookTest, AskBook_BestPriceIsTheLowest) {
    OrderBook book;

    book.add(ask(1, 52));
    book.add(ask(2, 50));
    book.add(ask(3, 51));

    EXPECT_EQ(*book.best_ask_price(), Price{50});
}

TEST(OrderBookTest, BestPriceIsIndependentOfInsertionOrder) {
    OrderBook ascending;
    OrderBook descending;

    for (std::int64_t price = 48; price <= 52; ++price) {
        ascending.add(bid(static_cast<std::uint64_t>(price), price));
    }
    for (std::int64_t price = 52; price >= 48; --price) {
        descending.add(bid(static_cast<std::uint64_t>(price), price));
    }

    EXPECT_EQ(ascending.best_bid_price(), descending.best_bid_price());
    EXPECT_EQ(*ascending.best_bid_price(), Price{52});
}

TEST(OrderBookTest, BothSidesCoexistAtTheSamePrice) {
    OrderBook book;

    book.add(bid(1, 50));
    book.add(ask(2, 50));

    EXPECT_EQ(*book.best_bid_price(), Price{50});
    EXPECT_EQ(*book.best_ask_price(), Price{50});
    EXPECT_EQ(ids_at(book, Side::Buy, 50), std::vector{OrderId{1}});
    EXPECT_EQ(ids_at(book, Side::Sell, 50), std::vector{OrderId{2}});
}

// ===========================================================================
// is_empty / front
// ===========================================================================

TEST(OrderBookTest, EmptyBook_BothSidesReportEmpty) {
    const OrderBook book;

    EXPECT_TRUE(book.is_empty(Side::Buy));
    EXPECT_TRUE(book.is_empty(Side::Sell));
}

TEST(OrderBookTest, AddingToOneSideLeavesTheOtherEmpty) {
    OrderBook book;

    book.add(bid(1, 50));

    EXPECT_FALSE(book.is_empty(Side::Buy));
    EXPECT_TRUE(book.is_empty(Side::Sell));
}

TEST(OrderBookTest, FrontOfAnEmptySideIsNull) {
    const OrderBook book;

    EXPECT_EQ(book.front(Side::Buy), nullptr);
    EXPECT_EQ(book.front(Side::Sell), nullptr);
}

TEST(OrderBookTest, FrontIsTheBestPricedEarliestOrder) {
    OrderBook book;
    book.add(bid(1, 49));
    book.add(bid(2, 50));
    book.add(bid(3, 50));

    const Order* front = book.front(Side::Buy);

    ASSERT_NE(front, nullptr);
    EXPECT_EQ(front->order_id(), OrderId{2});
    EXPECT_EQ(front->price(), Price{50});
}

TEST(OrderBookTest, FrontFollowsTheBestPriceWhenABetterLevelArrives) {
    OrderBook book;
    book.add(ask(1, 51));
    ASSERT_EQ(book.front(Side::Sell)->order_id(), OrderId{1});

    book.add(ask(2, 50));

    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{2});
}

// ===========================================================================
// FIFO within a level
// ===========================================================================

TEST(OrderBookTest, BidBook_SamePrice_StoredInArrivalOrder) {
    OrderBook book;

    book.add(bid(1, 50));
    book.add(bid(2, 50));
    book.add(bid(4, 50));
    book.add(bid(3, 50));

    EXPECT_EQ(ids_at(book, Side::Buy, 50),
              (std::vector{OrderId{1}, OrderId{2}, OrderId{4}, OrderId{3}}));
    EXPECT_TRUE(book.orders_at(Side::Sell, Price{50}).empty());
}

TEST(OrderBookTest, AskBook_SamePrice_StoredInArrivalOrder) {
    OrderBook book;

    book.add(ask(1, 50));
    book.add(ask(2, 50));
    book.add(ask(4, 50));
    book.add(ask(3, 50));

    EXPECT_EQ(ids_at(book, Side::Sell, 50),
              (std::vector{OrderId{1}, OrderId{2}, OrderId{4}, OrderId{3}}));
    EXPECT_TRUE(book.orders_at(Side::Buy, Price{50}).empty());
}

TEST(OrderBookTest, LevelsHoldOnlyTheirOwnOrders) {
    OrderBook book;

    book.add(bid(1, 50));
    book.add(bid(2, 50));
    book.add(bid(3, 50));
    book.add(bid(4, 49));
    book.add(bid(5, 49));

    EXPECT_EQ(book.orders_at(Side::Buy, Price{50}).size(), 3u);
    EXPECT_EQ(book.orders_at(Side::Buy, Price{49}).size(), 2u);
}

TEST(OrderBookTest, OrdersAtAPriceWithNoLevelIsEmpty) {
    OrderBook book;
    book.add(bid(1, 50));

    EXPECT_TRUE(book.orders_at(Side::Buy, Price{51}).empty());
    EXPECT_TRUE(book.orders_at(Side::Sell, Price{50}).empty());
}

TEST(OrderBookTest, OrdersAtCarriesFullOrderState) {
    OrderBook book;
    book.add(Order{OrderId{5}, Side::Sell, Price{4250}, Quantity{80}});

    const auto orders = book.orders_at(Side::Sell, Price{4250});

    ASSERT_EQ(orders.size(), 1u);
    EXPECT_EQ(orders.front().order_id(), OrderId{5});
    EXPECT_EQ(orders.front().side(), Side::Sell);
    EXPECT_EQ(orders.front().price(), Price{4250});
    EXPECT_EQ(orders.front().original_quantity(), Quantity{80});
    EXPECT_EQ(orders.front().remaining_quantity(), Quantity{80});
}

// ===========================================================================
// contains / find
// ===========================================================================

TEST(OrderBookTest, EmptyBookContainsNothing) {
    const OrderBook book;

    EXPECT_FALSE(book.contains(OrderId{1}));
    EXPECT_EQ(book.find(OrderId{1}), nullptr);
}

TEST(OrderBookTest, AddedOrderIsFindable) {
    OrderBook book;
    book.add(Order{OrderId{7}, Side::Sell, Price{4250}, Quantity{80}});

    ASSERT_TRUE(book.contains(OrderId{7}));
    const Order* found = book.find(OrderId{7});
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->order_id(), OrderId{7});
    EXPECT_EQ(found->side(), Side::Sell);
    EXPECT_EQ(found->price(), Price{4250});
    EXPECT_EQ(found->remaining_quantity(), Quantity{80});
}

TEST(OrderBookTest, FindReturnsTheLiveOrderNotACopy) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    const Order* found = book.find(OrderId{1});
    book.fill_front(Side::Sell, Quantity{40});

    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->remaining_quantity(), Quantity{60});
    EXPECT_EQ(found, book.front(Side::Sell));
}

TEST(OrderBookTest, UnknownIdIsNotFound) {
    OrderBook book;
    book.add(bid(1, 50));

    EXPECT_FALSE(book.contains(OrderId{2}));
    EXPECT_EQ(book.find(OrderId{2}), nullptr);
}

TEST(OrderBookTest, OrdersOnBothSidesAreIndexedTogether) {
    OrderBook book;

    book.add(bid(1, 50));
    book.add(ask(2, 51));

    EXPECT_TRUE(book.contains(OrderId{1}));
    EXPECT_TRUE(book.contains(OrderId{2}));
    EXPECT_EQ(book.find(OrderId{1})->side(), Side::Buy);
    EXPECT_EQ(book.find(OrderId{2})->side(), Side::Sell);
}

// ===========================================================================
// fill_front
// ===========================================================================

TEST(OrderBookTest, PartialFillLeavesTheOrderResting) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    book.fill_front(Side::Sell, Quantity{40});

    const Order* front = book.front(Side::Sell);
    ASSERT_NE(front, nullptr);
    EXPECT_EQ(front->order_id(), OrderId{1});
    EXPECT_EQ(front->remaining_quantity(), Quantity{60});
    EXPECT_EQ(front->original_quantity(), Quantity{100});
    EXPECT_TRUE(book.contains(OrderId{1}));
}

// A partial fill changes only the remaining quantity -- the order must not
// lose its place for having matched a smaller counter-order.
TEST(OrderBookTest, PartialFillPreservesQueuePosition) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 50, 100));

    book.fill_front(Side::Sell, Quantity{99});

    EXPECT_EQ(ids_at(book, Side::Sell, 50), (std::vector{OrderId{1}, OrderId{2}}));
    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{1});
}

TEST(OrderBookTest, ExactFillRemovesTheOrderFromTheBook) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 50, 100));

    book.fill_front(Side::Sell, Quantity{100});

    EXPECT_FALSE(book.contains(OrderId{1}));
    EXPECT_EQ(book.find(OrderId{1}), nullptr);
    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{2});
    EXPECT_EQ(ids_at(book, Side::Sell, 50), std::vector{OrderId{2}});
}

// An emptied level is removed, never retained as a stale entry.
TEST(OrderBookTest, FillingTheLastOrderAtALevelRemovesTheLevel) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 51, 100));

    book.fill_front(Side::Sell, Quantity{100});

    EXPECT_TRUE(book.orders_at(Side::Sell, Price{50}).empty());
    EXPECT_EQ(*book.best_ask_price(), Price{51});
    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{2});
}

TEST(OrderBookTest, FillingTheLastOrderEmptiesTheSide) {
    OrderBook book;
    book.add(bid(1, 50, 10));

    book.fill_front(Side::Buy, Quantity{10});

    EXPECT_TRUE(book.is_empty(Side::Buy));
    EXPECT_FALSE(book.best_bid_price().has_value());
    EXPECT_EQ(book.front(Side::Buy), nullptr);
    EXPECT_FALSE(book.contains(OrderId{1}));
}

TEST(OrderBookTest, SuccessivePartialFillsAccumulateThenRemove) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    book.fill_front(Side::Sell, Quantity{30});
    EXPECT_EQ(book.front(Side::Sell)->remaining_quantity(), Quantity{70});

    book.fill_front(Side::Sell, Quantity{70});
    EXPECT_TRUE(book.is_empty(Side::Sell));
}

TEST(OrderBookTest, FillingOneSideLeavesTheOtherUntouched) {
    OrderBook book;
    book.add(bid(1, 50, 100));
    book.add(ask(2, 51, 100));

    book.fill_front(Side::Sell, Quantity{100});

    EXPECT_TRUE(book.is_empty(Side::Sell));
    EXPECT_EQ(*book.best_bid_price(), Price{50});
    EXPECT_EQ(book.find(OrderId{1})->remaining_quantity(), Quantity{100});
}

TEST(OrderBookTest, ZeroFillLeavesTheOrderUnchanged) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    book.fill_front(Side::Sell, Quantity::zero());

    ASSERT_NE(book.front(Side::Sell), nullptr);
    EXPECT_EQ(book.front(Side::Sell)->remaining_quantity(), Quantity{100});
    EXPECT_TRUE(book.contains(OrderId{1}));
}

// ===========================================================================
// cancel
// ===========================================================================

TEST(OrderBookTest, CancelRemovesTheOrder) {
    OrderBook book;
    book.add(bid(1, 50));

    const auto result = book.cancel(OrderId{1});

    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(book.contains(OrderId{1}));
    EXPECT_EQ(book.find(OrderId{1}), nullptr);
    EXPECT_TRUE(book.is_empty(Side::Buy));
}

TEST(OrderBookTest, CancelOfAnUnknownIdIsRejected) {
    OrderBook book;
    book.add(bid(1, 50));

    const auto result = book.cancel(OrderId{99});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST(OrderBookTest, CancelOnAnEmptyBookIsRejected) {
    OrderBook book;

    const auto result = book.cancel(OrderId{1});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST(OrderBookTest, CancelIsNotIdempotent_SecondCancelIsRejected) {
    OrderBook book;
    book.add(bid(1, 50));
    ASSERT_TRUE(book.cancel(OrderId{1}).has_value());

    const auto second = book.cancel(OrderId{1});

    ASSERT_FALSE(second.has_value());
    EXPECT_EQ(second.error(), OrderError::UnknownOrder);
}

TEST(OrderBookTest, CancelOfAFilledOrderIsRejected) {
    OrderBook book;
    book.add(ask(1, 50, 10));
    book.fill_front(Side::Sell, Quantity{10});

    const auto result = book.cancel(OrderId{1});

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), OrderError::UnknownOrder);
}

TEST(OrderBookTest, CancelOfAPartiallyFilledOrderRemovesTheRemainder) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.fill_front(Side::Sell, Quantity{40});

    const auto result = book.cancel(OrderId{1});

    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(book.is_empty(Side::Sell));
    EXPECT_FALSE(book.contains(OrderId{1}));
}

// Cancelling must not disturb any other order's queue position.
TEST(OrderBookTest, CancellingTheMiddleOrderPreservesTheOthers) {
    OrderBook book;
    book.add(ask(1, 50));
    book.add(ask(2, 50));
    book.add(ask(3, 50));

    ASSERT_TRUE(book.cancel(OrderId{2}).has_value());

    EXPECT_EQ(ids_at(book, Side::Sell, 50), (std::vector{OrderId{1}, OrderId{3}}));
    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{1});
    EXPECT_TRUE(book.contains(OrderId{1}));
    EXPECT_TRUE(book.contains(OrderId{3}));
}

TEST(OrderBookTest, CancellingTheFrontPromotesTheNextArrival) {
    OrderBook book;
    book.add(ask(1, 50));
    book.add(ask(2, 50));

    ASSERT_TRUE(book.cancel(OrderId{1}).has_value());

    EXPECT_EQ(book.front(Side::Sell)->order_id(), OrderId{2});
    EXPECT_EQ(ids_at(book, Side::Sell, 50), std::vector{OrderId{2}});
}

TEST(OrderBookTest, CancellingTheBackPreservesTheFront) {
    OrderBook book;
    book.add(ask(1, 50));
    book.add(ask(2, 50));

    ASSERT_TRUE(book.cancel(OrderId{2}).has_value());

    EXPECT_EQ(ids_at(book, Side::Sell, 50), std::vector{OrderId{1}});
}

TEST(OrderBookTest, CancellingTheLastOrderAtALevelRemovesTheLevel) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 49));

    ASSERT_TRUE(book.cancel(OrderId{1}).has_value());

    EXPECT_TRUE(book.orders_at(Side::Buy, Price{50}).empty());
    EXPECT_EQ(*book.best_bid_price(), Price{49});
}

TEST(OrderBookTest, CancellingEveryOrderEmptiesTheBook) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 49));
    book.add(ask(3, 51));

    ASSERT_TRUE(book.cancel(OrderId{1}).has_value());
    ASSERT_TRUE(book.cancel(OrderId{2}).has_value());
    ASSERT_TRUE(book.cancel(OrderId{3}).has_value());

    EXPECT_TRUE(book.is_empty(Side::Buy));
    EXPECT_TRUE(book.is_empty(Side::Sell));
    EXPECT_FALSE(book.best_bid_price().has_value());
    EXPECT_FALSE(book.best_ask_price().has_value());
}

TEST(OrderBookTest, CancelFindsOrdersOnEitherSide) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(ask(2, 51));

    ASSERT_TRUE(book.cancel(OrderId{2}).has_value());

    EXPECT_TRUE(book.is_empty(Side::Sell));
    EXPECT_FALSE(book.is_empty(Side::Buy));
    EXPECT_TRUE(book.contains(OrderId{1}));
}

TEST(OrderBookTest, IdIsReusableAfterCancel) {
    OrderBook book;
    book.add(bid(1, 50, 10));
    ASSERT_TRUE(book.cancel(OrderId{1}).has_value());

    book.add(ask(1, 60, 20));

    ASSERT_TRUE(book.contains(OrderId{1}));
    EXPECT_EQ(book.find(OrderId{1})->side(), Side::Sell);
    EXPECT_EQ(book.find(OrderId{1})->price(), Price{60});
}

TEST(OrderBookTest, IdIsReusableAfterAFill) {
    OrderBook book;
    book.add(ask(1, 50, 10));
    book.fill_front(Side::Sell, Quantity{10});

    book.add(bid(1, 40, 5));

    ASSERT_TRUE(book.contains(OrderId{1}));
    EXPECT_EQ(book.find(OrderId{1})->side(), Side::Buy);
}

// The live-order index stores one iterator per order. Cancelling in an order
// unrelated to arrival is where a stale or dangling entry would surface -- this
// one earns its keep under ASan in particular.
TEST(OrderBookTest, InterleavedCancelsAndAddsKeepTheIndexConsistent) {
    OrderBook book;
    for (std::uint64_t id = 1; id <= 6; ++id) {
        book.add(ask(id, 50));
    }

    ASSERT_TRUE(book.cancel(OrderId{3}).has_value());
    ASSERT_TRUE(book.cancel(OrderId{1}).has_value());
    book.add(ask(7, 50));
    ASSERT_TRUE(book.cancel(OrderId{6}).has_value());
    book.add(ask(8, 49));

    EXPECT_EQ(ids_at(book, Side::Sell, 50),
              (std::vector{OrderId{2}, OrderId{4}, OrderId{5}, OrderId{7}}));
    EXPECT_EQ(ids_at(book, Side::Sell, 49), std::vector{OrderId{8}});
    EXPECT_EQ(*book.best_ask_price(), Price{49});

    for (const OrderId id : {OrderId{1}, OrderId{3}, OrderId{6}}) {
        EXPECT_FALSE(book.contains(id));
    }
    for (const OrderId id : {OrderId{2}, OrderId{4}, OrderId{5}, OrderId{7}, OrderId{8}}) {
        EXPECT_TRUE(book.contains(id));
    }
}

TEST(OrderBookTest, CancelAcrossManyLevelsLeavesNoEmptyLevelBehind) {
    OrderBook book;
    for (std::int64_t price = 45; price <= 55; ++price) {
        book.add(bid(static_cast<std::uint64_t>(price), price));
    }

    for (std::int64_t price = 45; price <= 55; price += 2) {
        ASSERT_TRUE(book.cancel(OrderId{static_cast<std::uint64_t>(price)}).has_value());
    }

    for (std::int64_t price = 45; price <= 55; ++price) {
        const bool cancelled = (price - 45) % 2 == 0;
        EXPECT_EQ(book.orders_at(Side::Buy, Price{price}).empty(), cancelled)
            << "price " << price;
    }
    EXPECT_EQ(*book.best_bid_price(), Price{54});
}

// ===========================================================================
// Fail-fast on internal invariant violations
// ===========================================================================

#if OME_ASSERTS_ENABLED

TEST(OrderBookDeathTest, AddingADuplicateLiveIdAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.add(bid(1, 51));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, FillingAnEmptySideAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.fill_front(Side::Buy, Quantity{1});
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
