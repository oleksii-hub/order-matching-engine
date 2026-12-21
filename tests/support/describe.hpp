#pragma once

#include <api/kill_reason.hpp>
#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <api/replace_request.hpp>
#include <api/replace_result.hpp>
#include <api/submit_result.hpp>
#include <core/order.hpp>
#include <core/order_id.hpp>
#include <core/order_type.hpp>
#include <core/price.hpp>
#include <core/quantity.hpp>
#include <core/side.hpp>
#include <core/time_in_force.hpp>
#include <core/trade.hpp>

#include <ostream>
#include <sstream>
#include <string>

// Readable names for every value a failure message can mention.
namespace ome::test_support {

inline const char* name_of(OrderError error) {
    switch (error) {
        case OrderError::DuplicateId: return "DuplicateId";
        case OrderError::UnknownOriginalOrder: return "UnknownOriginalOrder";
        case OrderError::InvalidSide: return "InvalidSide";
        case OrderError::InvalidOrderTypeTimeInForce: return "InvalidOrderTypeTimeInForce";
        case OrderError::LimitOrderRequiresPrice: return "LimitOrderRequiresPrice";
        case OrderError::MarketOrderCarriesPrice: return "MarketOrderCarriesPrice";
        case OrderError::InvalidQuantity: return "InvalidQuantity";
        case OrderError::QuantityOutOfRange: return "QuantityOutOfRange";
        case OrderError::InvalidPrice: return "InvalidPrice";
        case OrderError::PriceOutOfRange: return "PriceOutOfRange";
        case OrderError::SideChangeOnReplace: return "SideChangeOnReplace";
        case OrderError::ReplaceQuantityBelowExecuted: return "ReplaceQuantityBelowExecuted";
        case OrderError::LiveOrdersLimitExceeded: return "LiveOrdersLimitExceeded";
        case OrderError::UnknownOrder: return "UnknownOrder";
    }
    return "?";
}

inline const char* name_of(SubmitOutcome outcome) {
    switch (outcome) {
        case SubmitOutcome::Rested: return "Rested";
        case SubmitOutcome::PartiallyFilled: return "PartiallyFilled";
        case SubmitOutcome::FullyFilled: return "FullyFilled";
        case SubmitOutcome::Killed: return "Killed";
    }
    return "?";
}

inline const char* name_of(KillReason reason) {
    switch (reason) {
        case KillReason::TimeInForce: return "TimeInForce";
        case KillReason::Unfillable: return "Unfillable";
    }
    return "?";
}

inline const char* name_of(Side side) {
    switch (side) {
        case Side::Buy: return "Buy";
        case Side::Sell: return "Sell";
    }
    return "?";
}

inline const char* name_of(OrderType type) {
    switch (type) {
        case OrderType::Limit: return "Limit";
        case OrderType::Market: return "Market";
    }
    return "?";
}

inline const char* name_of(TimeInForce time_in_force) {
    switch (time_in_force) {
        case TimeInForce::GoodTillCancel: return "GTC";
        case TimeInForce::ImmediateOrCancel: return "IOC";
        case TimeInForce::FillOrKill: return "FOK";
    }
    return "?";
}

inline std::string describe(const Order& order) {
    std::ostringstream out;
    out << "{id=" << order.id().value() << " side=" << name_of(order.side())
        << " price=" << order.price().ticks() << " remaining=" << order.remaining_quantity().value()
        << " original=" << order.original_quantity().value() << "}";
    return out.str();
}

inline std::string describe(const Trade& trade) {
    std::ostringstream out;
    out << "{trade=" << trade.trade_id.value() << " maker=" << trade.maker_order_id.value()
        << " taker=" << trade.taker_order_id.value()
        << " aggressor=" << name_of(trade.aggressor_side) << " price=" << trade.price.ticks()
        << " qty=" << trade.quantity.value() << "}";
    return out.str();
}

inline std::string describe(const OrderRequest& request) {
    std::ostringstream out;
    out << "{id=" << request.id << " side=" << name_of(request.side)
        << " type=" << name_of(request.type)
        << " tif=" << (request.time_in_force ? name_of(*request.time_in_force) : "default")
        << " price=";
    if (request.price) {
        out << *request.price;
    } else {
        out << "none";
    }
    out << " qty=" << request.quantity << "}";
    return out.str();
}

inline std::string describe(const ReplaceRequest& request) {
    return "{original=" + std::to_string(request.original_id) +
           " replacement=" + describe(request.replacement) + "}";
}

inline std::string describe(const SubmitResult& result) {
    std::ostringstream out;
    out << "{outcome=" << name_of(result.outcome())
        << " resting=" << result.resting_quantity().value()
        << " killed=" << result.killed_quantity().value();
    if (const auto reason = result.kill_reason()) {
        out << " reason=" << name_of(*reason);
    }
    out << " trades=[";
    for (const Trade& trade : result.trades()) {
        out << describe(trade);
    }
    out << "]}";
    return out.str();
}

inline std::string describe(const ReplaceResult& result) {
    std::ostringstream out;
    out << "{cancelled=" << result.cancelled_quantity().value()
        << " priority_retained=" << (result.priority_retained() ? "yes" : "no")
        << " replacement=" << describe(result.replacement()) << "}";
    return out.str();
}

} // namespace ome::test_support

// Found by GoogleTest through argument-dependent lookup, so a failed EXPECT_EQ
// prints the value rather than its bytes.
namespace ome {

inline void PrintTo(const Price& price, std::ostream* out) {
    *out << "Price{" << price.ticks() << "}";
}

inline void PrintTo(const Quantity& quantity, std::ostream* out) {
    *out << "Quantity{" << quantity.value() << "}";
}

inline void PrintTo(const OrderId& id, std::ostream* out) {
    *out << "OrderId{" << id.value() << "}";
}

inline void PrintTo(const Trade& trade, std::ostream* out) {
    *out << test_support::describe(trade);
}

inline void PrintTo(const Order& order, std::ostream* out) {
    *out << test_support::describe(order);
}

inline void PrintTo(Side side, std::ostream* out) {
    *out << test_support::name_of(side);
}

inline void PrintTo(OrderType type, std::ostream* out) {
    *out << test_support::name_of(type);
}

inline void PrintTo(TimeInForce time_in_force, std::ostream* out) {
    *out << test_support::name_of(time_in_force);
}

inline void PrintTo(SubmitOutcome outcome, std::ostream* out) {
    *out << test_support::name_of(outcome);
}

inline void PrintTo(KillReason reason, std::ostream* out) {
    *out << test_support::name_of(reason);
}

inline void PrintTo(OrderError error, std::ostream* out) {
    *out << test_support::name_of(error);
}

inline void PrintTo(const SubmitResult& result, std::ostream* out) {
    *out << test_support::describe(result);
}

inline void PrintTo(const ReplaceResult& result, std::ostream* out) {
    *out << test_support::describe(result);
}

} // namespace ome
