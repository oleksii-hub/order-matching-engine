#ifndef OME_TESTS_SUPPORT_REFERENCE_MODEL_HPP
#define OME_TESTS_SUPPORT_REFERENCE_MODEL_HPP

#include <api/order_error.hpp>
#include <api/order_request.hpp>
#include <core/order.hpp>
#include <core/trade.hpp>

#include <algorithm>
#include <cstdint>
#include <expected>
#include <vector>

namespace ome::test_support {

// A second matching engine, written to be obviously correct rather than fast:
// resting orders in one flat vector, scanned linearly for the best price. The
// complexity bounds of spec 9.3 constrain the engine under test, not its oracle.
//
// It exists because the engine's other tests cannot catch a consistently wrong
// matcher. Invariants, conservation and determinism are all self-consistency
// properties: an engine that always picks the wrong maker satisfies every one.
class ReferenceModel {
public:
    std::expected<std::vector<Trade>, OrderError> submit(const OrderRequest& request) {
        if (request.quantity <= 0) {
            return std::unexpected(OrderError::InvalidQuantity);
        }
        if (request.price <= 0) {
            return std::unexpected(OrderError::InvalidPrice);
        }

        const OrderId id{request.id};

        // Uniqueness is scoped to live orders (spec 3.2): an id is free again
        // once its order leaves the book. If that rule is ever tightened, this
        // line changes and the differential test proves the engine agrees.
        if (find(id) != nullptr) {
            return std::unexpected(OrderError::DuplicateId);
        }

        std::vector<Trade> trades;
        std::int64_t remaining = request.quantity;
        const Side opposite = request.side == Side::Buy ? Side::Sell : Side::Buy;

        while (remaining > 0) {
            Resting* maker = best(opposite);
            if (maker == nullptr) {
                break;
            }

            const bool crosses = request.side == Side::Buy ? request.price >= maker->price
                                                           : request.price <= maker->price;
            if (!crosses) {
                break;
            }

            const std::int64_t quantity = std::min(remaining, maker->remaining);
            trades.push_back(Trade{.trade_id = TradeId{next_trade_++},
                                   .maker_order_id = maker->id,
                                   .taker_order_id = id,
                                   .aggressor_side = request.side,
                                   .price = Price{maker->price},
                                   .quantity = Quantity{quantity}});

            remaining -= quantity;
            maker->remaining -= quantity;

            if (maker->remaining == 0) {
                erase(maker->id);
            }
        }

        if (remaining > 0) {
            resting_.push_back(Resting{.id = id,
                                       .side = request.side,
                                       .price = request.price,
                                       .remaining = remaining,
                                       .original = request.quantity,
                                       .arrival = next_arrival_++});
        }

        return trades;
    }

    std::expected<Quantity, OrderError> cancel(OrderId id) {
        const Resting* order = find(id);
        if (order == nullptr) {
            return std::unexpected(OrderError::UnknownOrder);
        }

        const Quantity removed{order->remaining};
        erase(id);
        return removed;
    }

    // Best price first, arrival order within a price -- the ordering
    // resting_orders() produces from the real book.
    [[nodiscard]] std::vector<Order> resting_orders(Side side) const {
        std::vector<Resting> selected;
        for (const Resting& order : resting_) {
            if (order.side == side) {
                selected.push_back(order);
            }
        }

        std::sort(selected.begin(), selected.end(), [side](const Resting& a, const Resting& b) {
            if (a.price != b.price) {
                return side == Side::Buy ? a.price > b.price : a.price < b.price;
            }
            return a.arrival < b.arrival;
        });

        std::vector<Order> orders;
        orders.reserve(selected.size());
        for (const Resting& order : selected) {
            Order rebuilt{order.id, order.side, Price{order.price}, Quantity{order.original}};
            rebuilt.reduce_quantity(Quantity{order.original - order.remaining});
            orders.push_back(rebuilt);
        }
        return orders;
    }

private:
    struct Resting {
        OrderId id;
        Side side;
        std::int64_t price;
        std::int64_t remaining;
        std::int64_t original;
        std::uint64_t arrival;
    };

    [[nodiscard]] Resting* find(OrderId id) {
        for (Resting& order : resting_) {
            if (order.id == id) {
                return &order;
            }
        }
        return nullptr;
    }

    [[nodiscard]] const Resting* find(OrderId id) const {
        for (const Resting& order : resting_) {
            if (order.id == id) {
                return &order;
            }
        }
        return nullptr;
    }

    // Best price, ties broken by earliest arrival. A linear scan, on purpose.
    [[nodiscard]] Resting* best(Side side) {
        Resting* found = nullptr;
        for (Resting& order : resting_) {
            if (order.side != side) {
                continue;
            }
            if (found == nullptr) {
                found = &order;
                continue;
            }
            const bool better = side == Side::Buy ? order.price > found->price
                                                  : order.price < found->price;
            const bool tied = order.price == found->price;
            if (better || (tied && order.arrival < found->arrival)) {
                found = &order;
            }
        }
        return found;
    }

    void erase(OrderId id) {
        std::erase_if(resting_, [id](const Resting& order) { return order.id == id; });
    }

    std::vector<Resting> resting_;
    TradeId::value_type next_trade_{1};
    std::uint64_t next_arrival_{0};
};

} // namespace ome::test_support

#endif // OME_TESTS_SUPPORT_REFERENCE_MODEL_HPP
