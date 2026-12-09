#pragma once

#include "api/kill_reason.hpp"
#include "core/quantity.hpp"
#include "core/trade.hpp"
#include "diagnostics/assert.hpp"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace ome {

enum class SubmitOutcome : std::uint8_t { Rested, PartiallyFilled, FullyFilled, Killed };

class SubmitResult {
public:
    [[nodiscard]] static constexpr SubmitResult rested(Quantity resting) noexcept {
        return SubmitResult{SubmitOutcome::Rested, {}, resting, std::nullopt};
    }

    [[nodiscard]] static constexpr SubmitResult partially_filled(std::vector<Trade> trades,
                                                                 Quantity resting) noexcept {
        return SubmitResult{SubmitOutcome::PartiallyFilled, std::move(trades), resting,
                            std::nullopt};
    }

    [[nodiscard]] static constexpr SubmitResult fully_filled(std::vector<Trade> trades) noexcept {
        return SubmitResult{SubmitOutcome::FullyFilled, std::move(trades), Quantity::zero(),
                            std::nullopt};
    }

    [[nodiscard]] static constexpr SubmitResult killed(std::vector<Trade> trades, KillReason reason,
                                                       Quantity quantity) noexcept {
        return SubmitResult{SubmitOutcome::Killed, std::move(trades), Quantity::zero(),
                            Kill{.reason = reason, .quantity = quantity}};
    }

    [[nodiscard]] constexpr SubmitOutcome outcome() const noexcept {
        return outcome_;
    }

    [[nodiscard]] constexpr const std::vector<Trade>& trades() const& noexcept {
        return trades_;
    }

    [[nodiscard]] constexpr std::vector<Trade> trades() && noexcept {
        return std::move(trades_);
    }

    [[nodiscard]] constexpr Quantity resting_quantity() const noexcept {
        return resting_quantity_;
    }

    [[nodiscard]] constexpr Quantity killed_quantity() const noexcept {
        return kill_ ? kill_->quantity : Quantity::zero();
    }

    [[nodiscard]] constexpr std::optional<KillReason> kill_reason() const noexcept {
        if (kill_) {
            return kill_->reason;
        }

        return std::nullopt;
    }

    friend constexpr bool operator==(const SubmitResult&, const SubmitResult&) = default;

private:
    struct Kill {
        KillReason reason;
        Quantity quantity;

        friend constexpr bool operator==(const Kill&, const Kill&) = default;
    };

    constexpr SubmitResult(SubmitOutcome outcome, std::vector<Trade> trades, Quantity resting,
                           std::optional<Kill> kill) noexcept
        : outcome_(outcome), trades_(std::move(trades)), resting_quantity_(resting), kill_(kill) {
        switch (outcome_) {
            case SubmitOutcome::Rested:
                OME_ASSERT(trades_.empty());
                OME_ASSERT(!resting_quantity_.is_zero());
                OME_ASSERT(!kill_);
                break;
            case SubmitOutcome::PartiallyFilled:
                OME_ASSERT(!trades_.empty());
                OME_ASSERT(!resting_quantity_.is_zero());
                OME_ASSERT(!kill_);
                break;
            case SubmitOutcome::FullyFilled:
                OME_ASSERT(!trades_.empty());
                OME_ASSERT(resting_quantity_.is_zero());
                OME_ASSERT(!kill_);
                break;
            case SubmitOutcome::Killed:
                OME_ASSERT(resting_quantity_.is_zero());
                OME_ASSERT(kill_.has_value());
                OME_ASSERT(!kill_->quantity.is_zero());
                break;
        }
    }

    SubmitOutcome outcome_;
    std::vector<Trade> trades_;
    Quantity resting_quantity_;
    std::optional<Kill> kill_;
};

} // namespace ome
