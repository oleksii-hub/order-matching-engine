#pragma once

#include "core/quantity.hpp"
#include "core/trade.hpp"
#include <vector>

namespace ome {

enum class SubmitOutcome {
    Rested,
    PartiallyFilled,
    FullyFilled,
};

struct SubmitResult {
    std::vector<Trade> trades;
    Quantity resting_quantity;

    [[nodiscard]] constexpr SubmitOutcome outcome() const noexcept {
        if (trades.empty()) {
            return SubmitOutcome::Rested;
        }

        return resting_quantity.is_zero() ? SubmitOutcome::FullyFilled
                                          : SubmitOutcome::PartiallyFilled;
    }
};

} // namespace ome
