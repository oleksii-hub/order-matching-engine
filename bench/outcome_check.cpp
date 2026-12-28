#include "outcome_check.hpp"

#include <cstddef>

namespace ome::bench {

namespace {

[[nodiscard]] bool filled_by(const SubmitResult& result, std::size_t makers) noexcept {
    return result.outcome() == SubmitOutcome::FullyFilled && result.trades().size() == makers;
}

} // namespace

bool is_expected(OperationKind kind,
                 const std::expected<SubmitResult, OrderError>& result) noexcept {
    if (!result) {
        return false;
    }

    switch (kind) {
        case OperationKind::PassiveSubmit: return result->outcome() == SubmitOutcome::Rested;
        case OperationKind::TakeOneMaker: return filled_by(*result, 1);
        case OperationKind::SweepTenMakers: return filled_by(*result, SweepMakers);
        case OperationKind::Cancel:
        case OperationKind::ReplaceInPlace:
        case OperationKind::ReplaceAndRequeue: return false;
    }
    return false;
}

bool is_expected(OperationKind kind,
                 const std::expected<ReplaceResult, OrderError>& result) noexcept {
    if (!result || result->replacement().outcome() != SubmitOutcome::Rested) {
        return false;
    }

    return kind == (result->priority_retained() ? OperationKind::ReplaceInPlace
                                                : OperationKind::ReplaceAndRequeue);
}

bool is_expected(OperationKind kind, const std::expected<Quantity, OrderError>& result) noexcept {
    return result.has_value() && kind == OperationKind::Cancel;
}

} // namespace ome::bench
