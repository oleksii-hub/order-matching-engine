#include <support/book_invariants.hpp>
#include <support/book_view.hpp>

#include <book/order_book.hpp>
#include <core/order.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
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

    EXPECT_FALSE(book.best_bid_price().has_value());
    EXPECT_FALSE(book.best_ask_price().has_value());
    EXPECT_TRUE(book.is_empty(Side::Buy));
    EXPECT_TRUE(book.is_empty(Side::Sell));
    EXPECT_FALSE(book.best_order(Side::Buy).has_value());
}

TEST(OrderBookTest, TheBestBidIsTheHighestAndTheBestAskTheLowest) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(bid(2, 48));
    book.add(bid(3, 49));
    book.add(ask(4, 52));
    book.add(ask(5, 51));

    EXPECT_EQ(book.best_bid_price(), Price{50});
    EXPECT_EQ(book.best_ask_price(), Price{51});
}

TEST(OrderBookTest, LevelPricesRunFromBestToWorst) {
    OrderBook book;
    book.add(bid(1, 48));
    book.add(bid(2, 50));
    book.add(bid(3, 49));
    book.add(ask(4, 53));
    book.add(ask(5, 51));

    EXPECT_EQ(book.level_prices(Side::Buy), (std::vector{Price{50}, Price{49}, Price{48}}));
    EXPECT_EQ(book.level_prices(Side::Sell), (std::vector{Price{51}, Price{53}}));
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

    EXPECT_EQ(ascending.level_prices(Side::Buy), descending.level_prices(Side::Buy));
    EXPECT_EQ(ascending.best_bid_price(), Price{52});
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

    const auto level = book.orders_at(Side::Buy, Price{50});

    ASSERT_EQ(level.size(), 1u);
    EXPECT_EQ(level.front().order_id(), OrderId{1});
    EXPECT_EQ(level.front().side(), Side::Buy);
    EXPECT_EQ(level.front().price(), Price{50});
    EXPECT_EQ(level.front().original_quantity(), Quantity{10});
    EXPECT_TRUE(book.orders_at(Side::Buy, Price{99}).empty());
}

// --- The live-order index ---------------------------------------------------

TEST(OrderBookTest, AddedOrdersAreIndexedOnBothSides) {
    OrderBook book;
    book.add(bid(1, 50));
    book.add(ask(2, 51));

    EXPECT_TRUE(book.contains(OrderId{1}));
    EXPECT_TRUE(book.contains(OrderId{2}));
    EXPECT_FALSE(book.contains(OrderId{3}));
}

// --- Consuming liquidity from the best order --------------------------------

TEST(OrderBookTest, ReduceBestLeavesAPartiallyFilledOrderInPlace) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 50, 100));

    const auto remaining = book.reduce_best(Side::Sell, Quantity{40});

    EXPECT_EQ(remaining, Quantity{60});
    EXPECT_EQ(book.best_order(Side::Sell)->id, OrderId{1});
    EXPECT_EQ(resting_ids(book, Side::Sell), (std::vector{OrderId{1}, OrderId{2}}));
    EXPECT_TRUE(book.contains(OrderId{1}));
}

TEST(OrderBookTest, ReduceBestRetiresAnOrderItEmpties) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 50, 100));

    const auto remaining = book.reduce_best(Side::Sell, Quantity{100});

    EXPECT_TRUE(remaining->is_zero());
    EXPECT_FALSE(book.contains(OrderId{1}));
    EXPECT_EQ(resting_ids(book, Side::Sell), std::vector{OrderId{2}});
}

TEST(OrderBookTest, ReduceBestRemovesALevelItEmpties) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.add(ask(2, 51, 100));

    book.reduce_best(Side::Sell, Quantity{100});

    EXPECT_TRUE(book.orders_at(Side::Sell, Price{50}).empty());
    EXPECT_EQ(book.level_prices(Side::Sell), std::vector{Price{51}});
    EXPECT_EQ(book.best_ask_price(), Price{51});
}

TEST(OrderBookTest, ReduceBestEmptyingTheLastOrderEmptiesTheSide) {
    OrderBook book;
    book.add(bid(1, 50, 10));
    book.add(ask(2, 51, 10));

    book.reduce_best(Side::Buy, Quantity{10});

    EXPECT_TRUE(book.is_empty(Side::Buy));
    EXPECT_FALSE(book.best_bid_price().has_value());
    EXPECT_FALSE(book.best_order(Side::Buy).has_value());
    // The other side is untouched.
    EXPECT_EQ(book.best_ask_price(), Price{51});
}

TEST(OrderBookTest, SuccessiveReductionsAccumulate) {
    OrderBook book;
    book.add(ask(1, 50, 100));

    EXPECT_EQ(book.reduce_best(Side::Sell, Quantity{30}), Quantity{70});
    EXPECT_EQ(book.reduce_best(Side::Sell, Quantity{70}), Quantity::zero());
    EXPECT_TRUE(book.is_empty(Side::Sell));
}

// reduce_best is total, not preconditioned: an empty side answers "nothing"
// rather than relying on an assertion that a release build compiles out.
TEST(OrderBookTest, ReduceBestOnAnEmptySideReportsNothing) {
    OrderBook book;
    book.add(bid(1, 50, 10));

    EXPECT_FALSE(book.reduce_best(Side::Sell, Quantity{10}).has_value());

    // The populated side is untouched by the miss.
    EXPECT_EQ(book.best_bid_price(), Price{50});
    EXPECT_TRUE(book_invariants_hold(book));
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

    book.reduce_best(Side::Sell, Quantity{40});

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
    EXPECT_FALSE(book.contains(OrderId{1}));
    EXPECT_TRUE(book.is_empty(Side::Buy));
}

TEST(OrderBookTest, RemoveReportsOnlyTheUnfilledRemainder) {
    OrderBook book;
    book.add(ask(1, 50, 100));
    book.reduce_best(Side::Sell, Quantity{40});

    EXPECT_EQ(book.remove(OrderId{1}), Quantity{60});
}

TEST(OrderBookTest, RemovingAnUnknownIdReportsNothing) {
    OrderBook book;
    book.add(bid(1, 50));

    EXPECT_FALSE(book.remove(OrderId{99}).has_value());

    ASSERT_TRUE(book.remove(OrderId{1}).has_value());
    EXPECT_FALSE(book.remove(OrderId{1}).has_value());
    EXPECT_TRUE(book.is_empty(Side::Buy));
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

    EXPECT_EQ(book.level_prices(Side::Buy), std::vector{Price{49}});
    EXPECT_EQ(book.best_bid_price(), Price{49});
    EXPECT_TRUE(book_invariants_hold(book));
}

TEST(OrderBookTest, ARepopulatedLevelStartsEmpty) {
    OrderBook book;
    book.add(bid(1, 50));
    ASSERT_TRUE(book.remove(OrderId{1}).has_value());

    book.add(bid(2, 50));

    EXPECT_EQ(resting_ids(book, Side::Buy), std::vector{OrderId{2}});
}

// --- Value semantics --------------------------------------------------------

// The index holds iterators into the levels, so a copy would leave them pointing
// into the original. Moving node-based containers keeps them valid.
TEST(OrderBookTest, TheBookIsMovableButNotCopyable) {
    static_assert(!std::is_copy_constructible_v<OrderBook>);
    static_assert(!std::is_copy_assignable_v<OrderBook>);
    static_assert(std::is_nothrow_move_constructible_v<OrderBook>);

    OrderBook original;
    original.add(bid(1, 50, 100));
    original.add(ask(2, 51, 100));

    const OrderBook moved = std::move(original);

    EXPECT_TRUE(moved.contains(OrderId{1}));
    EXPECT_EQ(moved.best_bid_price(), Price{50});
    EXPECT_EQ(moved.best_ask_price(), Price{51});
    EXPECT_EQ(resting_ids(moved, Side::Buy), std::vector{OrderId{1}});
}

// A moved-to book's index must still resolve, which it only does if the
// iterators survived the move.
TEST(OrderBookTest, AMovedBookCanStillBeMutatedThroughItsIndex) {
    OrderBook original;
    original.add(bid(1, 50, 100));
    original.add(bid(2, 50, 100));

    OrderBook moved = std::move(original);

    EXPECT_EQ(moved.remove(OrderId{1}), Quantity{100});
    EXPECT_EQ(resting_ids(moved, Side::Buy), std::vector{OrderId{2}});
    EXPECT_TRUE(book_invariants_hold(moved));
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

#endif // OME_ASSERTS_ENABLED

} // namespace
