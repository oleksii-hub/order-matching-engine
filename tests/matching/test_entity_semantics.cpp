#include <book/order_book.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <type_traits>

// The engine and its book are entities: each has one identity for its whole
// life, so neither can be copied or moved.
namespace {

using namespace ome;

template <typename T>
constexpr bool is_pinned = !std::is_copy_constructible_v<T> && !std::is_copy_assignable_v<T> &&
                           !std::is_move_constructible_v<T> && !std::is_move_assignable_v<T>;

TEST(EntitySemanticsTest, TheEngineIsNeitherCopyableNorMovable) {
    static_assert(is_pinned<MatchingEngine>);
    SUCCEED();
}

TEST(EntitySemanticsTest, TheBookIsNeitherCopyableNorMovable) {
    static_assert(is_pinned<OrderBook>);
    SUCCEED();
}

} // namespace
