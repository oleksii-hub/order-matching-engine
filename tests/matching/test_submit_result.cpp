#include <support/book_view.hpp>
#include <support/engine_fixture.hpp>

#include <gtest/gtest.h>

// What a submission answers with. The outcome must be explicit, not something
// the caller reconstructs by summing trades and comparing against what it sent,
// so each of the three cases is checked on all three fields at once.
//
//   outcome           | trades | resting qty | order is live?
//   ------------------|--------|-------------|---------------
//   rested            | none   | = original  | yes
//   partially filled  | >= 1   | >= 1        | yes
//   fully filled      | >= 1   | 0           | no
namespace {

using namespace ome;
using namespace ome::test_support;

using SubmitResultTest = EngineTest;

// --- The three rows ---------------------------------------------------------

TEST_F(SubmitResultTest, ANonCrossingOrderRestsWholeAndStaysLive) {
    const auto result = submit(1, Side::Buy, 50, 100);

    EXPECT_EQ(result.outcome(), SubmitOutcome::Rested);
    EXPECT_TRUE(result.trades().empty());
    EXPECT_EQ(result.resting_quantity(), Quantity{100});
    EXPECT_TRUE(contains(book(), OrderId{1}));
}

TEST_F(SubmitResultTest, APartiallyFilledOrderReportsWhatIsLeftAndStaysLive) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 40));

    const auto result = submit(2, Side::Buy, 50, 100);

    EXPECT_EQ(result.outcome(), SubmitOutcome::PartiallyFilled);
    ASSERT_EQ(result.trades().size(), 1u);
    EXPECT_EQ(result.resting_quantity(), Quantity{60});
    EXPECT_TRUE(contains(book(), OrderId{2}));
}

TEST_F(SubmitResultTest, AFullyFilledOrderReportsNothingRestingAndIsNotLive) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 100));

    const auto result = submit(2, Side::Buy, 50, 100);

    EXPECT_EQ(result.outcome(), SubmitOutcome::FullyFilled);
    ASSERT_EQ(result.trades().size(), 1u);
    EXPECT_TRUE(result.resting_quantity().is_zero());
    EXPECT_FALSE(contains(book(), OrderId{2}));
}

// --- The result agrees with the book ----------------------------------------

// The reported remainder must be the quantity actually resting, or a caller
// reconciling positions against the book would drift.
TEST_F(SubmitResultTest, TheReportedRemainderIsWhatTheBookHolds) {
    ASSERT_TRUE(rest(1, Side::Sell, 49, 20));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 30));

    const auto result = submit(3, Side::Buy, 50, 100);

    ASSERT_EQ(result.trades().size(), 2u);
    EXPECT_EQ(result.resting_quantity(), Quantity{50});

    const auto resting = book().find(OrderId{3});
    ASSERT_TRUE(resting.has_value());
    EXPECT_EQ(resting->remaining_quantity, result.resting_quantity());
}

// Conservation at the boundary: executed plus remaining accounts for the whole
// submission, using only what the caller can see.
TEST_F(SubmitResultTest, ExecutedPlusRestingEqualsTheSubmittedQuantity) {
    ASSERT_TRUE(rest(1, Side::Sell, 49, 20));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 30));

    constexpr std::int64_t submitted = 100;
    const auto result = submit(3, Side::Buy, 55, submitted);

    std::int64_t executed = 0;
    for (const auto& trade : result.trades()) {
        executed += trade.quantity.value();
    }

    EXPECT_EQ(executed + result.resting_quantity().value(), submitted);
}

// A sweep that clears the whole book still reports its own leftover.
TEST_F(SubmitResultTest, ATakerLargerThanTheBookReportsTheUnfilledBalance) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 51, 10));

    const auto result = submit(3, Side::Buy, 60, 100);

    EXPECT_EQ(result.outcome(), SubmitOutcome::PartiallyFilled);
    EXPECT_EQ(result.trades().size(), 2u);
    EXPECT_EQ(result.resting_quantity(), Quantity{80});
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// --- The outcome cannot contradict the fields it is derived from ------------

// A taker that consumed exactly the book is the case where "rested" and "fully
// filled" are easiest to confuse.
TEST_F(SubmitResultTest, ATakerMatchingTheBookExactlyIsFullyFilledNotRested) {
    ASSERT_TRUE(rest(1, Side::Sell, 50, 10));
    ASSERT_TRUE(rest(2, Side::Sell, 50, 10));

    const auto result = submit(3, Side::Buy, 50, 20);

    EXPECT_EQ(result.outcome(), SubmitOutcome::FullyFilled);
    EXPECT_FALSE(result.trades().empty());
    EXPECT_TRUE(result.resting_quantity().is_zero());
    EXPECT_TRUE(is_empty(book(), Side::Buy));
    EXPECT_TRUE(is_empty(book(), Side::Sell));
}

// A rejection carries no result at all -- there is no "rejected" outcome to
// confuse with a zero-quantity acceptance.
TEST_F(SubmitResultTest, ARejectionCarriesAReasonRatherThanAnOutcome) {
    const auto result = engine.submit(OrderRequest{1, Side::Buy, 50, 0});

    ASSERT_TRUE(rejected_with(result, OrderError::InvalidQuantity));
    EXPECT_TRUE(is_empty(book(), Side::Buy));
}

} // namespace
