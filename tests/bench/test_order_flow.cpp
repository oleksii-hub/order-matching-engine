#include <order_flow.hpp>

#include <inspection/book_inspection.hpp>
#include <matching/matching_engine.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace ome;
using namespace ome::bench;

FlowConfig shortened(FlowConfig config) {
    config.warmup_blocks = 10;
    config.measured_blocks = 100;
    return config;
}

void append_fields(std::vector<std::uint64_t>& fields, const OrderRequest& request) {
    fields.insert(fields.end(),
                  {request.id, static_cast<std::uint64_t>(request.side),
                   static_cast<std::uint64_t>(request.price.value_or(0)),
                   static_cast<std::uint64_t>(request.quantity),
                   static_cast<std::uint64_t>(request.type),
                   static_cast<std::uint64_t>(request.time_in_force.value_or(TimeInForce{}))});
}

void append_fields(std::vector<std::uint64_t>& fields, const CancelRequest& request) {
    fields.push_back(request.order_id);
}

void append_fields(std::vector<std::uint64_t>& fields, const ReplaceRequest& request) {
    fields.push_back(request.original_id);
    append_fields(fields, request.replacement);
}

std::vector<std::uint64_t> fields_of(const OrderFlow& flow) {
    std::vector<std::uint64_t> fields;
    for (const auto* operations : {&flow.warmup, &flow.measured}) {
        for (const Operation& operation : *operations) {
            fields.push_back(static_cast<std::uint64_t>(operation.kind));
            std::visit([&](const auto& request) { append_fields(fields, request); },
                       operation.request);
        }
    }
    return fields;
}

std::uint64_t fnv1a_fingerprint(const OrderFlow& flow) {
    std::uint64_t hash = 14695981039346656037U;
    for (const std::uint64_t field : fields_of(flow)) {
        hash = (hash ^ field) * 1099511628211U;
    }
    return hash;
}

bool rests(MatchingEngine& engine, const Operation& operation) {
    const auto result = engine.submit(std::get<OrderRequest>(operation.request));
    return result && result->outcome() == SubmitOutcome::Rested;
}

bool fills_against(MatchingEngine& engine, const Operation& operation, std::size_t makers) {
    const auto live_before = engine.book().live_order_count();
    const auto result = engine.submit(std::get<OrderRequest>(operation.request));
    return result && result->outcome() == SubmitOutcome::FullyFilled &&
           result->trades().size() == makers &&
           engine.book().live_order_count() == live_before - static_cast<std::int64_t>(makers);
}

bool replaces(MatchingEngine& engine, const Operation& operation, bool priority_retained) {
    const auto result = engine.replace(std::get<ReplaceRequest>(operation.request));
    return result && result->priority_retained() == priority_retained &&
           result->replacement().outcome() == SubmitOutcome::Rested;
}

bool does_what_its_kind_says(MatchingEngine& engine, const Operation& operation) {
    switch (operation.kind) {
        case OperationKind::PassiveSubmit: return rests(engine, operation);
        case OperationKind::TakeOneMaker: return fills_against(engine, operation, 1);
        case OperationKind::SweepTenMakers: return fills_against(engine, operation, 10);
        case OperationKind::Cancel:
            return engine.cancel(std::get<CancelRequest>(operation.request).order_id).has_value();
        case OperationKind::ReplaceInPlace: return replaces(engine, operation, true);
        case OperationKind::ReplaceAndRequeue: return replaces(engine, operation, false);
    }
    return false;
}

TEST(OrderFlowTest, TheSameSeedGivesTheSameFlow) {
    const FlowConfig config = shortened(ShallowBook);

    EXPECT_EQ(fields_of(generate_flow(config)), fields_of(generate_flow(config)));
}

TEST(OrderFlowTest, AnotherSeedGivesAnotherFlow) {
    const FlowConfig config = shortened(ShallowBook);
    FlowConfig reseeded = config;
    ++reseeded.seed;

    EXPECT_NE(fields_of(generate_flow(config)), fields_of(generate_flow(reseeded)));
}

// Latencies are only comparable between runs of the same flow. If this value
// has to change, every baseline recorded before the change is void.
TEST(OrderFlowTest, TheFlowIsTheOneTheBaselineWasRecordedWith) {
    EXPECT_EQ(fnv1a_fingerprint(generate_flow(shortened(ShallowBook))), 6315207831667252442U);
    EXPECT_EQ(fnv1a_fingerprint(generate_flow(shortened(DeepBook))), 9357473105249463862U);
}

TEST(OrderFlowTest, EveryMeasuredBlockHoldsExactlyTheDocumentedMix) {
    const FlowConfig config = shortened(ShallowBook);
    const OrderFlow flow = generate_flow(config);
    ASSERT_EQ(flow.measured.size(), config.measured_blocks * BlockSize);

    const std::span<const Operation> measured{flow.measured};
    for (std::size_t block = 0; block < config.measured_blocks; ++block) {
        const auto operations = measured.subspan(block * BlockSize, BlockSize);
        for (const MixEntry& entry : OperationMix) {
            EXPECT_EQ(std::ranges::count(operations, entry.kind, &Operation::kind),
                      static_cast<std::ptrdiff_t>(entry.per_block))
                << "block " << block << ", kind " << static_cast<int>(entry.kind);
        }
    }
}

TEST(OrderFlowTest, TakersUseEveryLegalOrderTypeAndTimeInForce) {
    std::set<std::pair<OrderType, TimeInForce>> styles;
    for (const Operation& operation : generate_flow(shortened(ShallowBook)).measured) {
        if (operation.kind == OperationKind::TakeOneMaker ||
            operation.kind == OperationKind::SweepTenMakers) {
            const auto& request = std::get<OrderRequest>(operation.request);
            styles.emplace(request.type, request.time_in_force.value());
        }
    }

    EXPECT_EQ(styles.size(), 5U);
}

class OrderFlowReplayTest : public ::testing::TestWithParam<FlowConfig> {};

TEST_P(OrderFlowReplayTest, EveryOperationDoesWhatItsKindSaysAndTheBookKeepsItsDepth) {
    const FlowConfig config = shortened(GetParam());
    const OrderFlow flow = generate_flow(config);
    const auto depth = static_cast<std::int64_t>(config.live_orders);
    MatchingEngine engine;

    for (const Operation& operation : flow.warmup) {
        ASSERT_TRUE(does_what_its_kind_says(engine, operation));
    }
    EXPECT_EQ(engine.book().live_order_count(), depth);

    for (std::size_t i = 0; i < flow.measured.size(); ++i) {
        ASSERT_TRUE(does_what_its_kind_says(engine, flow.measured[i])) << "operation " << i;
        if ((i + 1) % BlockSize == 0) {
            ASSERT_EQ(engine.book().live_order_count(), depth) << "after operation " << i;
        }
    }

    EXPECT_LE(level_prices(engine.book(), Side::Buy).size(), config.levels_per_side);
    EXPECT_LE(level_prices(engine.book(), Side::Sell).size(), config.levels_per_side);
}

INSTANTIATE_TEST_SUITE_P(BenchmarkBooks, OrderFlowReplayTest,
                         ::testing::Values(ShallowBook, DeepBook), [](const auto& param_info) {
                             return param_info.index == 0 ? "ShallowBook" : "DeepBook";
                         });

} // namespace
