#pragma once

#include <api/order_request.hpp>
#include <api/replace_request.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace ome::bench {

enum class OperationKind : std::uint8_t {
    PassiveSubmit,
    TakeOneMaker,
    SweepTenMakers,
    Cancel,
    ReplaceInPlace,
    ReplaceAndRequeue,
};

struct CancelRequest {
    std::uint64_t order_id;
};

struct Operation {
    OperationKind kind;
    std::variant<OrderRequest, CancelRequest, ReplaceRequest> request;
};

struct MixEntry {
    OperationKind kind;
    std::size_t per_block;
};

inline constexpr std::size_t SweepMakers = 10;
inline constexpr std::size_t BlockSize = 100;
inline constexpr std::array OperationMix{
    MixEntry{.kind = OperationKind::PassiveSubmit, .per_block = 54},
    MixEntry{.kind = OperationKind::TakeOneMaker, .per_block = 4},
    MixEntry{.kind = OperationKind::SweepTenMakers, .per_block = 2},
    MixEntry{.kind = OperationKind::Cancel, .per_block = 30},
    MixEntry{.kind = OperationKind::ReplaceInPlace, .per_block = 5},
    MixEntry{.kind = OperationKind::ReplaceAndRequeue, .per_block = 5},
};

struct FlowConfig {
    std::uint64_t seed;
    std::size_t live_orders;
    std::size_t levels_per_side;
    std::size_t warmup_blocks;
    std::size_t measured_blocks;
};

inline constexpr FlowConfig ShallowBook{.seed = 20261227,
                                        .live_orders = 1'000,
                                        .levels_per_side = 50,
                                        .warmup_blocks = 10'000,
                                        .measured_blocks = 10'000};

inline constexpr FlowConfig DeepBook{.seed = 20261227,
                                     .live_orders = 100'000,
                                     .levels_per_side = 500,
                                     .warmup_blocks = 10'000,
                                     .measured_blocks = 10'000};

struct OrderFlow {
    std::vector<Operation> warmup;
    std::vector<Operation> measured;
};

[[nodiscard]] OrderFlow generate_flow(const FlowConfig& config) noexcept;

} // namespace ome::bench
