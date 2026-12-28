#include <outcome_check.hpp>

#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <expected>

namespace {

using namespace ome;
using namespace ome::bench;

class OutcomeCheckTest : public ::testing::Test {
protected:
    std::expected<SubmitResult, OrderError> submit(Side side, std::int64_t quantity,
                                                   TimeInForce time_in_force) {
        return engine_.submit(OrderRequest{.id = next_id_++,
                                           .side = side,
                                           .price = 100,
                                           .quantity = quantity,
                                           .type = OrderType::Limit,
                                           .time_in_force = time_in_force});
    }

    std::expected<ReplaceResult, OrderError> replace(std::uint64_t original_id,
                                                     std::int64_t price) {
        return engine_.replace(ReplaceRequest{
            .original_id = original_id,
            .replacement = OrderRequest{.id = next_id_++,
                                        .side = Side::Sell,
                                        .price = price,
                                        .quantity = 10,
                                        .type = OrderType::Limit,
                                        .time_in_force = TimeInForce::GoodTillCancel}});
    }

    void rest_makers(int count) {
        for (int i = 0; i < count; ++i) {
            ASSERT_TRUE(submit(Side::Sell, 10, TimeInForce::GoodTillCancel));
        }
    }

    MatchingEngine engine_;
    std::uint64_t next_id_ = 1;
};

TEST_F(OutcomeCheckTest, ARestingOrderIsOnlyAPassiveSubmit) {
    const auto rested = submit(Side::Sell, 10, TimeInForce::GoodTillCancel);

    EXPECT_TRUE(is_expected(OperationKind::PassiveSubmit, rested));
    EXPECT_FALSE(is_expected(OperationKind::TakeOneMaker, rested));
}

TEST_F(OutcomeCheckTest, AFillCountsOnlyForTheNumberOfMakersItTook) {
    rest_makers(11);
    const auto took_one = submit(Side::Buy, 10, TimeInForce::GoodTillCancel);
    const auto took_ten = submit(Side::Buy, 100, TimeInForce::FillOrKill);

    EXPECT_TRUE(is_expected(OperationKind::TakeOneMaker, took_one));
    EXPECT_FALSE(is_expected(OperationKind::SweepTenMakers, took_one));
    EXPECT_TRUE(is_expected(OperationKind::SweepTenMakers, took_ten));
    EXPECT_FALSE(is_expected(OperationKind::TakeOneMaker, took_ten));
}

TEST_F(OutcomeCheckTest, AnAcceptedButKilledTakerIsNotAFill) {
    rest_makers(1);
    const auto unfillable = submit(Side::Buy, 100, TimeInForce::FillOrKill);
    const auto partly_killed = submit(Side::Buy, 100, TimeInForce::ImmediateOrCancel);
    ASSERT_TRUE(unfillable.has_value());
    ASSERT_TRUE(partly_killed.has_value());

    EXPECT_FALSE(is_expected(OperationKind::SweepTenMakers, unfillable));
    EXPECT_FALSE(is_expected(OperationKind::TakeOneMaker, partly_killed));
}

TEST_F(OutcomeCheckTest, AReplaceCountsOnlyForThePriorityItKept) {
    rest_makers(1);
    const auto in_place = replace(1, 100);
    const auto requeued = replace(2, 101);

    EXPECT_TRUE(is_expected(OperationKind::ReplaceInPlace, in_place));
    EXPECT_FALSE(is_expected(OperationKind::ReplaceAndRequeue, in_place));
    EXPECT_TRUE(is_expected(OperationKind::ReplaceAndRequeue, requeued));
    EXPECT_FALSE(is_expected(OperationKind::ReplaceInPlace, requeued));
}

TEST_F(OutcomeCheckTest, ARejectionIsNeverExpected) {
    EXPECT_FALSE(is_expected(OperationKind::PassiveSubmit,
                             submit(Side::Sell, 0, TimeInForce::GoodTillCancel)));
    EXPECT_FALSE(is_expected(OperationKind::ReplaceInPlace, replace(999, 100)));
    EXPECT_FALSE(is_expected(OperationKind::Cancel, engine_.cancel(999)));
}

} // namespace
