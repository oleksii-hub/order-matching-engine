#include "order_flow.hpp"

#include <diagnostics/assert.hpp>
#include <matching/matching_engine.hpp>

#include <algorithm>
#include <optional>
#include <random>
#include <utility>

namespace ome::bench {

namespace {

constexpr std::int64_t MidPrice = 1'000'000;
constexpr std::int64_t LotSize = 100;

struct ExecutionStyle {
    OrderType type;
    TimeInForce time_in_force;
};

constexpr std::array TakerStyles{
    ExecutionStyle{.type = OrderType::Limit, .time_in_force = TimeInForce::GoodTillCancel},
    ExecutionStyle{.type = OrderType::Limit, .time_in_force = TimeInForce::ImmediateOrCancel},
    ExecutionStyle{.type = OrderType::Limit, .time_in_force = TimeInForce::FillOrKill},
    ExecutionStyle{.type = OrderType::Market, .time_in_force = TimeInForce::ImmediateOrCancel},
    ExecutionStyle{.type = OrderType::Market, .time_in_force = TimeInForce::FillOrKill},
};

using Block = std::array<OperationKind, BlockSize>;

[[nodiscard]] constexpr std::size_t per_block(OperationKind kind) noexcept {
    return std::ranges::find(OperationMix, kind, &MixEntry::kind)->per_block;
}

[[nodiscard]] constexpr std::size_t mix_total() noexcept {
    std::size_t total = 0;
    for (const MixEntry& entry : OperationMix) {
        total += entry.per_block;
    }
    return total;
}

static_assert(mix_total() == BlockSize);
static_assert(per_block(OperationKind::PassiveSubmit) ==
                  per_block(OperationKind::Cancel) + per_block(OperationKind::TakeOneMaker) +
                      (SweepMakers * per_block(OperationKind::SweepTenMakers)),
              "a block must leave the number of live orders unchanged");

[[nodiscard]] constexpr Block ordered_block() noexcept {
    Block block{};
    OperationKind* next = block.data();
    for (const MixEntry& entry : OperationMix) {
        next = std::fill_n(next, entry.per_block, entry.kind);
    }
    return block;
}

// The standard fixes this engine's output but not that of its distributions or
// of std::shuffle, so those would give a different flow on each compiler.
class RandomSource {
public:
    explicit RandomSource(std::uint64_t seed) noexcept : engine_(seed) {}

    [[nodiscard]] std::size_t below(std::size_t bound) noexcept {
        return static_cast<std::size_t>(engine_() % bound);
    }

    void shuffle(Block& block) noexcept {
        for (std::size_t remaining = block.size(); remaining > 1; --remaining) {
            std::swap(block.at(remaining - 1), block.at(below(remaining)));
        }
    }

private:
    std::mt19937_64 engine_;
};

class FlowGenerator {
public:
    explicit FlowGenerator(const FlowConfig& config) noexcept
        : levels_per_side_(config.levels_per_side), random_(config.seed) {
        OME_ASSERT_MSG(levels_per_side_ > 1, "requeueing needs another level to move to");
    }

    [[nodiscard]] Operation next(OperationKind kind) noexcept {
        switch (kind) {
            case OperationKind::PassiveSubmit: return passive_submit();
            case OperationKind::TakeOneMaker: return taking_submit(kind, 1);
            case OperationKind::SweepTenMakers: return taking_submit(kind, SweepMakers);
            case OperationKind::Cancel: return cancel();
            case OperationKind::ReplaceInPlace: return replace_in_place();
            case OperationKind::ReplaceAndRequeue: return replace_and_requeue();
        }
        std::unreachable();
    }

    void append_blocks(std::vector<Operation>& operations, std::size_t count) noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            Block block = ordered_block();
            random_.shuffle(block);
            for (const OperationKind kind : block) {
                operations.push_back(next(kind));
            }
        }
    }

private:
    [[nodiscard]] Operation passive_submit() noexcept {
        const Side side = random_side();
        const OrderRequest request =
            resting_order(side, price_at(side, random_.below(levels_per_side_)));
        submit(request);
        live_ids_.push_back(request.id);
        return Operation{.kind = OperationKind::PassiveSubmit, .request = request};
    }

    [[nodiscard]] Operation taking_submit(OperationKind kind, std::size_t makers) noexcept {
        const Side side = random_side();
        const ExecutionStyle style = TakerStyles.at(random_.below(TakerStyles.size()));
        const bool is_limit = style.type == OrderType::Limit;
        const std::int64_t worst_price = price_at(opposite(side), levels_per_side_ - 1);

        const OrderRequest request{
            .id = next_id_++,
            .side = side,
            .price = is_limit ? std::optional{worst_price} : std::nullopt,
            .quantity = LotSize * static_cast<std::int64_t>(makers),
            .type = style.type,
            .time_in_force = style.time_in_force,
        };
        submit(request);
        return Operation{.kind = kind, .request = request};
    }

    [[nodiscard]] Operation cancel() noexcept {
        const CancelRequest request{.order_id = random_live_order().id.value()};
        [[maybe_unused]] const auto cancelled = engine_.cancel(request.order_id);
        OME_ASSERT(cancelled.has_value());
        return Operation{.kind = OperationKind::Cancel, .request = request};
    }

    [[nodiscard]] Operation replace_in_place() noexcept {
        const OrderSnapshot original = random_live_order();
        return replace(OperationKind::ReplaceInPlace, original, original.price.ticks());
    }

    [[nodiscard]] Operation replace_and_requeue() noexcept {
        const OrderSnapshot original = random_live_order();
        const std::size_t distance = 1 + random_.below(levels_per_side_ - 1);
        const std::size_t level = (level_of(original) + distance) % levels_per_side_;
        return replace(OperationKind::ReplaceAndRequeue, original, price_at(original.side, level));
    }

    [[nodiscard]] Operation replace(OperationKind kind, const OrderSnapshot& original,
                                    std::int64_t price) noexcept {
        const ReplaceRequest request{.original_id = original.id.value(),
                                     .replacement = resting_order(original.side, price)};
        const auto replaced = engine_.replace(request);
        OME_ASSERT(replaced.has_value());
        live_ids_.push_back(request.replacement.id);
        return Operation{.kind = kind, .request = request};
    }

    void submit(const OrderRequest& request) noexcept {
        const auto submitted = engine_.submit(request);
        OME_ASSERT(submitted.has_value());
    }

    [[nodiscard]] OrderRequest resting_order(Side side, std::int64_t price) noexcept {
        return OrderRequest{.id = next_id_++,
                            .side = side,
                            .price = price,
                            .quantity = LotSize,
                            .type = OrderType::Limit,
                            .time_in_force = TimeInForce::GoodTillCancel};
    }

    [[nodiscard]] OrderSnapshot random_live_order() noexcept {
        while (true) {
            OME_ASSERT_MSG(!live_ids_.empty(), "the flow emptied the book");
            std::uint64_t& picked = live_ids_.at(random_.below(live_ids_.size()));
            if (const auto order = engine_.book().find(OrderId{picked})) {
                return *order;
            }
            picked = live_ids_.back();
            live_ids_.pop_back();
        }
    }

    [[nodiscard]] Side random_side() noexcept {
        return random_.below(2) == 0 ? Side::Buy : Side::Sell;
    }

    [[nodiscard]] static std::int64_t price_at(Side side, std::size_t level) noexcept {
        const std::int64_t distance = static_cast<std::int64_t>(level) + 1;
        return side == Side::Buy ? MidPrice - distance : MidPrice + distance;
    }

    [[nodiscard]] static std::size_t level_of(const OrderSnapshot& order) noexcept {
        const std::int64_t price = order.price.ticks();
        const std::int64_t distance = order.side == Side::Buy ? MidPrice - price : price - MidPrice;
        return static_cast<std::size_t>(distance - 1);
    }

    std::size_t levels_per_side_;
    RandomSource random_;
    MatchingEngine engine_;
    std::vector<std::uint64_t> live_ids_;
    std::uint64_t next_id_ = 1;
};

} // namespace

OrderFlow generate_flow(const FlowConfig& config) noexcept {
    FlowGenerator generator{config};
    OrderFlow flow;

    flow.warmup.reserve(config.live_orders + (config.warmup_blocks * BlockSize));
    for (std::size_t i = 0; i < config.live_orders; ++i) {
        flow.warmup.push_back(generator.next(OperationKind::PassiveSubmit));
    }
    generator.append_blocks(flow.warmup, config.warmup_blocks);

    flow.measured.reserve(config.measured_blocks * BlockSize);
    generator.append_blocks(flow.measured, config.measured_blocks);

    return flow;
}

} // namespace ome::bench
