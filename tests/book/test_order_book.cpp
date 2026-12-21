#include <support/book_invariants.hpp>
#include <support/book_view.hpp>

#include <book/order_book.hpp>
#include <core/order.hpp>
#include <inspection/book_inspection.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

namespace {

using namespace ome;
using namespace ome::test_support;

Order bid(std::uint64_t id, std::int64_t price, std::int64_t quantity = 10) {
    return Order{OrderId{id}, Side::Buy, Price{price}, Quantity{quantity}};
}

Order ask(std::uint64_t id, std::int64_t price, std::int64_t quantity = 10) {
    return Order{OrderId{id}, Side::Sell, Price{price}, Quantity{quantity}};
}

// --- Best price and level ordering ------------------------------------------

TEST(OrderBookTest, AnEmptyBookHasNoBestPriceOnEitherSide) {
    const OrderBook book;

    EXPECT_FALSE(best_bid_price(book).has_value());
    EXPECT_FALSE(best_ask_price(book).has_value());
    EXPECT_TRUE(is_empty(book, Side::Buy));
    EXPECT_TRUE(is_empty(book, Side::Sell));
    EXPECT_FALSE(book.best_order(Side::Buy).has_value());
}

TEST(OrderBookTest, TheBestBidIsTheHighestAndTheBestAskTheLowest) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 48));
    book.add(bid(3, 49));
    book.add(ask(4, 52));
    book.add(ask(5, 51));

    EXPECT_EQ(best_bid_price(book), Price{50});
    EXPECT_EQ(best_ask_price(book), Price{51});
}

TEST(OrderBookTest, LevelPricesRunFromBestToWorst) {
    OrderBook book;
    book.add(bid(1, 48));
    book.add(bid(2, 50));
    book.add(bid(3, 49));
    book.add(ask(4, 53));
    book.add(ask(5, 51));

    EXPECT_EQ(level_prices(book, Side::Buy), (std::vector{Price{50}, Price{49}, Price{48}}));
    EXPECT_EQ(level_prices(book, Side::Sell), (std::vector{Price{51}, Price{53}}));
}

TEST(OrderBookTest, TheBestPriceDoesNotDependOnInsertionOrder) {
    OrderBook ascending;
    OrderBook descending;

    for (std::int64_t price = 48; price <= 52; ++price) {
        ascending.add(bid(static_cast<std::uint64_t>(price), price));
    }
    for (std::int64_t price = 52; price >= 48; --price) {
        descending.add(bid(static_cast<std::uint64_t>(price), price));
    }

    EXPECT_EQ(level_prices(ascending, Side::Buy), level_prices(descending, Side::Buy));
    EXPECT_EQ(best_bid_price(ascending), Price{52});
}

TEST(OrderBookTest, BothSidesCanHoldTheSamePrice) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(ask(2, 50));

    EXPECT_EQ(resting_ids(book, Side::Buy), std::vector{OrderId{1}});
    EXPECT_EQ(resting_ids(book, Side::Sell), std::vector{OrderId{2}});
}

// --- FIFO within a level ----------------------------------------------------

TEST(OrderBookTest, OrdersAtOnePriceKeepArrivalOrder) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 50));
    book.add(bid(4, 50));
    book.add(bid(3, 50));

    EXPECT_EQ(resting_ids(book, Side::Buy),
              (std::vector{OrderId{1}, OrderId{2}, OrderId{4}, OrderId{3}}));
}

TEST(OrderBookTest, BestOrderIsTheEarliestArrivalAtTheBestPrice) {
    OrderBook book;
    book.add(bid(1, 49));
    book.add(bid(2, 50));
    book.add(bid(3, 50));

    const auto best = book.best_order(Side::Buy);

    ASSERT_TRUE(best.has_value());
    EXPECT_EQ(best->id, OrderId{2});
    EXPECT_EQ(best->price, Price{50});
    EXPECT_EQ(best->remaining_quantity, Quantity{10});
}

TEST(OrderBookTest, ABetterLevelTakesOverAsBestOrder) {
    OrderBook book;
    book.add(ask(1, 51));
    ASSERT_EQ(book.best_order(Side::Sell)->id, OrderId{1});

    book.add(ask(2, 50));

    EXPECT_EQ(book.best_order(Side::Sell)->id, OrderId{2});
}

TEST(OrderBookTest, OrdersAtReportsOnlyThatLevelAndCarriesFullState) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 49));
    book.add(ask(3, 50));

    const auto level = orders_at(book, Side::Buy, Price{50});

    ASSERT_EQ(level.size(), 1u);
    EXPECT_EQ(level.front().id(), OrderId{1});
    EXPECT_EQ(level.front().side(), Side::Buy);
    EXPECT_EQ(level.front().price(), Price{50});
    EXPECT_EQ(level.front().original_quantity(), Quantity{10});
    EXPECT_TRUE(orders_at(book, Side::Buy, Price{99}).empty());
}

// --- The live-order index ---------------------------------------------------

TEST(OrderBookTest, AddedOrdersAreIndexedOnBothSides) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(ask(2, 51));

    EXPECT_TRUE(contains(book, OrderId{1}));
    EXPECT_TRUE(contains(book, OrderId{2}));
    EXPECT_FALSE(contains(book, OrderId{3}));
}

// --- Consuming liquidity from the best order --------------------------------

TEST(OrderBookTest, FillBestLeavesAPartiallyFilledOrderInPlace) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 50, 100));

    const MakerFill fill = book.fill_best(Side::Sell, Quantity{40});

    EXPECT_EQ(fill.maker_id, OrderId{1});
    EXPECT_EQ(fill.price, Price{50});
    EXPECT_EQ(fill.quantity, Quantity{40});
    EXPECT_EQ(book.find(OrderId{1})->remaining_quantity, Quantity{60});
    EXPECT_EQ(book.best_order(Side::Sell)->id, OrderId{1});
    EXPECT_EQ(resting_ids(book, Side::Sell), (std::vector{OrderId{1}, OrderId{2}}));
    EXPECT_TRUE(contains(book, OrderId{1}));
}

TEST(OrderBookTest, FillBestRetiresAnOrderItEmpties) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 50, 100));

    const MakerFill fill = book.fill_best(Side::Sell, Quantity{100});

    EXPECT_EQ(fill.maker_id, OrderId{1});
    EXPECT_EQ(fill.quantity, Quantity{100});
    EXPECT_FALSE(contains(book, OrderId{1}));
    EXPECT_EQ(resting_ids(book, Side::Sell), std::vector{OrderId{2}});
}

TEST(OrderBookTest, FillBestNeverTakesMoreThanTheMakerHolds) {
    OrderBook book;
    book.add(ask(1, 50, 30));
    book.add(ask(2, 50, 100));

    const MakerFill fill = book.fill_best(Side::Sell, Quantity{100});

    EXPECT_EQ(fill.maker_id, OrderId{1});
    EXPECT_EQ(fill.quantity, Quantity{30});
    EXPECT_EQ(resting_ids(book, Side::Sell), std::vector{OrderId{2}});
    EXPECT_EQ(book.find(OrderId{2})->remaining_quantity, Quantity{100});
}

TEST(OrderBookTest, FillBestRemovesALevelItEmpties) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 51, 100));

    static_cast<void>(book.fill_best(Side::Sell, Quantity{100}));

    EXPECT_TRUE(orders_at(book, Side::Sell, Price{50}).empty());
    EXPECT_EQ(level_prices(book, Side::Sell), std::vector{Price{51}});
    EXPECT_EQ(best_ask_price(book), Price{51});
}

TEST(OrderBookTest, FillBestEmptyingTheLastOrderEmptiesTheSide) {
    OrderBook book;
    book.add(bid(1, 50, 10));
    book.add(ask(2, 51, 10));

    static_cast<void>(book.fill_best(Side::Buy, Quantity{10}));

    EXPECT_TRUE(is_empty(book, Side::Buy));
    EXPECT_FALSE(best_bid_price(book).has_value());
    EXPECT_FALSE(book.best_order(Side::Buy).has_value());
    // The other side is untouched.
    EXPECT_EQ(best_ask_price(book), Price{51});
}

TEST(OrderBookTest, SuccessiveFillsAccumulate) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    EXPECT_EQ(book.fill_best(Side::Sell, Quantity{30}).quantity, Quantity{30});
    EXPECT_EQ(book.find(OrderId{1})->remaining_quantity, Quantity{70});
    EXPECT_EQ(book.fill_best(Side::Sell, Quantity{70}).quantity, Quantity{70});
    EXPECT_TRUE(is_empty(book, Side::Sell));
}

// --- Looking up a live order by id -----------------------------------------

TEST(OrderBookTest, FindReportsALiveOrdersPriceAndRemainder) {
    OrderBook book;
    book.add(bid(1, 50, 100));
    book.add(ask(2, 51, 40));

    const auto found = book.find(OrderId{1});

    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->id, OrderId{1});
    EXPECT_EQ(found->price, Price{50});
    EXPECT_EQ(found->remaining_quantity, Quantity{100});
    EXPECT_EQ(book.find(OrderId{2})->remaining_quantity, Quantity{40});
}

// The remainder must track fills, or the accessor reports a stale number that
// conservation checks would then trust.
TEST(OrderBookTest, FindTracksPartialFills) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    static_cast<void>(book.fill_best(Side::Sell, Quantity{40}));

    EXPECT_EQ(book.find(OrderId{1})->remaining_quantity, Quantity{60});
}

TEST(OrderBookTest, FindReportsNothingForAnIdThatIsNotLive) {
    OrderBook book;
    book.add(bid(1, 50, 10));

    EXPECT_FALSE(book.find(OrderId{99}).has_value());

    ASSERT_TRUE(book.remove(OrderId{1}).has_value());
    EXPECT_FALSE(book.find(OrderId{1}).has_value());
}

// find() hands back a value, not a handle: there is no route from it back into
// the book, so it cannot be used to mutate a resting order or outlive one.
TEST(OrderBookTest, FindReturnsAValueNotAHandle) {
    static_assert(std::is_same_v<decltype(std::declval<const OrderBook&>().find(OrderId{1})),
                                 std::optional<OrderSnapshot>>);
    SUCCEED();
}

// --- Withdrawing a resting order --------------------------------------------

TEST(OrderBookTest, RemoveReportsTheQuantityItWithdrew) {
    OrderBook book;
    book.add(bid(1, 50, 100));

    const auto removed = book.remove(OrderId{1});

    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, Quantity{100});
    EXPECT_FALSE(contains(book, OrderId{1}));
    EXPECT_TRUE(is_empty(book, Side::Buy));
}

TEST(OrderBookTest, RemoveReportsOnlyTheUnfilledRemainder) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    static_cast<void>(book.fill_best(Side::Sell, Quantity{40}));

    EXPECT_EQ(book.remove(OrderId{1}), Quantity{60});
}

TEST(OrderBookTest, RemovingAnUnknownIdReportsNothing) {
    OrderBook book;
    book.add(bid(1, 50));

    EXPECT_FALSE(book.remove(OrderId{99}).has_value());

    ASSERT_TRUE(book.remove(OrderId{1}).has_value());
    EXPECT_FALSE(book.remove(OrderId{1}).has_value());
    EXPECT_TRUE(is_empty(book, Side::Buy));
}

TEST(OrderBookTest, RemoveDisturbsNoOtherOrdersPosition) {
    OrderBook book;
    book.add(ask(1, 50));
    book.add(ask(2, 50));
    book.add(ask(3, 50));

    ASSERT_TRUE(book.remove(OrderId{2}).has_value());

    EXPECT_EQ(resting_ids(book, Side::Sell), (std::vector{OrderId{1}, OrderId{3}}));
    EXPECT_EQ(book.best_order(Side::Sell)->id, OrderId{1});
}

TEST(OrderBookTest, RemovingTheLastOrderAtALevelRemovesTheLevel) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 49));

    ASSERT_TRUE(book.remove(OrderId{1}).has_value());

    EXPECT_EQ(level_prices(book, Side::Buy), std::vector{Price{49}});
    EXPECT_EQ(best_bid_price(book), Price{49});
    EXPECT_TRUE(book_invariants_hold(book));
}

TEST(OrderBookTest, ARepopulatedLevelStartsEmpty) {
    OrderBook book;
    book.add(bid(1, 50));
    ASSERT_TRUE(book.remove(OrderId{1}).has_value());

    book.add(bid(2, 50));

    EXPECT_EQ(resting_ids(book, Side::Buy), std::vector{OrderId{2}});
}

// --- Amend in place ---------------------------------------------------------
//
// The priority-keeping half of a replace: a new id and a smaller or equal
// remainder take over the original's exact queue slot.

TEST(OrderBookTest, AmendInPlaceTakesTheOriginalsExactQueueSlot) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 50));
    book.add(bid(3, 50));
    book.add(bid(4, 49));

    book.amend_in_place(OrderId{2}, bid(5, 50, 4));

    EXPECT_EQ(queue_at(book, Side::Buy, 50), (std::vector{OrderId{1}, OrderId{5}, OrderId{3}}));
    EXPECT_EQ(queue_at(book, Side::Buy, 49), std::vector{OrderId{4}});
    EXPECT_FALSE(book.find(OrderId{2}).has_value());
    EXPECT_EQ(book.live_order_count(), 4);
    EXPECT_TRUE(book_invariants_hold(book));
}

TEST(OrderBookTest, AmendInPlaceReportsTheReplacementThroughTheIndex) {
    OrderBook book;
    book.add(ask(1, 50, 10));

    book.amend_in_place(OrderId{1}, ask(2, 50, 7));

    const auto found = book.find(OrderId{2});
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->side, Side::Sell);
    EXPECT_EQ(found->price, Price{50});
    EXPECT_EQ(found->original_quantity, Quantity{7});
    EXPECT_EQ(found->remaining_quantity, Quantity{7});
    EXPECT_EQ(book.remove(OrderId{2}), Quantity{7});
    EXPECT_TRUE(is_empty(book, Side::Sell));
}

TEST(OrderBookTest, AmendInPlaceAtTheFrontKeepsTheReplacementBest) {
    OrderBook book;
    book.add(ask(1, 50));
    book.add(ask(2, 50));

    book.amend_in_place(OrderId{1}, ask(3, 50, 5));

    const auto best = book.best_order(Side::Sell);
    ASSERT_TRUE(best.has_value());
    EXPECT_EQ(best->id, OrderId{3});

    const MakerFill fill = book.fill_best(Side::Sell, Quantity{5});
    EXPECT_EQ(fill.maker_id, OrderId{3});
    EXPECT_EQ(queue_at(book, Side::Sell, 50), std::vector{OrderId{2}});
}

// Equal is allowed: an unchanged replace only renames the order.
TEST(OrderBookTest, AmendInPlaceAcceptsAnEqualRemainder) {
    OrderBook book;
    book.add(bid(1, 50, 10));

    book.amend_in_place(OrderId{1}, bid(2, 50, 10));

    EXPECT_EQ(resting_ids(book, Side::Buy), std::vector{OrderId{2}});
    EXPECT_EQ(resting_quantity(book, Side::Buy), 10);
}

// The bound is what remains, not what the original started with.
TEST(OrderBookTest, AmendInPlaceOfAPartiallyFilledOrderIsBoundByItsRemainder) {
    OrderBook book;
    book.add(ask(1, 50, 10));
    static_cast<void>(book.fill_best(Side::Sell, Quantity{4}));

    book.amend_in_place(OrderId{1}, ask(2, 50, 6));

    const auto found = book.find(OrderId{2});
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->original_quantity, Quantity{6});
    EXPECT_EQ(found->remaining_quantity, Quantity{6});
    EXPECT_TRUE(book_invariants_hold(book));
}

// --- Fail-fast on internal invariant violations -----------------------------
//
// add() trusts the engine to hand it only unfilled orders under fresh ids; a
// violation is an engine bug and must abort rather than corrupt the index.

#if OME_ASSERTS_ENABLED

TEST(OrderBookDeathTest, AddingALiveIdAgainAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.add(bid(1, 51));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AddingAFullyFilledOrderAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            Order filled = bid(1, 50, 10);
            filled.reduce_quantity(Quantity{10});
            book.add(filled);
        },
        "OME_ASSERT failed");
}

// fill_best is preconditioned on a populated side: the engine only calls it
// after seeing a crossing maker, so an empty side is an engine bug.
TEST(OrderBookDeathTest, FillBestOnAnEmptySideAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50, 10));
            static_cast<void>(book.fill_best(Side::Sell, Quantity{10}));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AZeroFillAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(ask(1, 50, 10));
            static_cast<void>(book.fill_best(Side::Sell, Quantity::zero()));
        },
        "OME_ASSERT failed");
}

// amend_in_place trusts the engine to have checked the replace already; each
// precondition it would otherwise silently violate must abort instead.

TEST(OrderBookDeathTest, AmendingAnOrderThatIsNotLiveAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.amend_in_place(OrderId{9}, bid(2, 50, 5));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AmendingIntoAnIdThatIsAlreadyLiveAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.add(bid(2, 50));
            book.amend_in_place(OrderId{1}, bid(2, 50, 5));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AmendingUnderTheOriginalsOwnIdAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.amend_in_place(OrderId{1}, bid(1, 50, 5));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AmendingWithAFilledReplacementAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            Order filled = bid(2, 50, 5);
            filled.reduce_quantity(Quantity{5});
            book.amend_in_place(OrderId{1}, filled);
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AmendingAcrossSidesAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.amend_in_place(OrderId{1}, ask(2, 50, 5));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AmendingToAnotherPriceAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(bid(1, 50));
            book.amend_in_place(OrderId{1}, bid(2, 51, 5));
        },
        "OME_ASSERT failed");
}

TEST(OrderBookDeathTest, AmendingAboveTheRemainingQuantityAborts) {
    EXPECT_DEATH(
        {
            OrderBook book;
            book.add(ask(1, 50, 10));
            static_cast<void>(book.fill_best(Side::Sell, Quantity{4}));
            book.amend_in_place(OrderId{1}, ask(2, 50, 7));
        },
        "OME_ASSERT failed");
}

#endif // OME_ASSERTS_ENABLED

} // namespace
