#pragma once

#include "api/submit_result.hpp"
#include "core/quantity.hpp"
#include "diagnostics/assert.hpp"

#include <utility>

namespace ome {

class ReplaceResult {
public:
    [[nodiscard]] static constexpr ReplaceResult retained(SubmitResult replacement,
                                                          Quantity cancelled) noexcept {
        OME_ASSERT(replacement.outcome() == SubmitOutcome::Rested);
        return ReplaceResult{std::move(replacement), cancelled, true};
    }

    [[nodiscard]] static constexpr ReplaceResult resubmitted(SubmitResult replacement,
                                                             Quantity cancelled) noexcept {
        OME_ASSERT(replacement.outcome() != SubmitOutcome::Killed);
        return ReplaceResult{std::move(replacement), cancelled, false};
    }

    [[nodiscard]] constexpr const SubmitResult& replacement() const& noexcept {
        return replacement_;
    }

    [[nodiscard]] constexpr SubmitResult replacement() && noexcept {
        return std::move(replacement_);
    }

    [[nodiscard]] constexpr Quantity cancelled_quantity() const noexcept {
        return cancelled_quantity_;
    }

    [[nodiscard]] constexpr bool priority_retained() const noexcept {
        return priority_retained_;
    }

    friend constexpr bool operator==(const ReplaceResult&, const ReplaceResult&) = default;

private:
    constexpr ReplaceResult(SubmitResult replacement, Quantity cancelled,
                            bool priority_retained) noexcept
        : replacement_(std::move(replacement)), cancelled_quantity_(cancelled),
          priority_retained_(priority_retained) {
        OME_ASSERT(!cancelled_quantity_.is_zero());
    }

    SubmitResult replacement_;
    Quantity cancelled_quantity_;
    bool priority_retained_;
};

} // namespace ome
