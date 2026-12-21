#pragma once

#include <support/requests.hpp>

#include <api/order_limits.hpp>
#include <api/order_request.hpp>
#include <api/replace_request.hpp>
#include <core/order_type.hpp>
#include <core/side.hpp>
#include <core/time_in_force.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <variant>
#include <vector>

// Operation scripts: a fixed hand-written one per version, and a seeded
// generator for the property tests.
namespace ome::test_support {

struct CancelOp {
    std::uint64_t id;
};

struct ReplaceOp {
    ReplaceRequest request;
};

// A variant rather than a struct with every payload: each operation carries
// exactly the fields it needs and no never-read placeholders.
using Operation = std::variant<OrderRequest, CancelOp, ReplaceOp>;

inline Operation submit_op(std::uint64_t id, Side side, std::int64_t price, std::int64_t quantity) {
    return OrderRequest{id, side, price, quantity};
}

inline Operation cancel_op(std::uint64_t id) {
    return CancelOp{id};
}

inline Operation replace_op(std::uint64_t original, std::uint64_t new_id, Side side,
                            std::int64_t price, std::int64_t quantity) {
    return ReplaceOp{replace_of(original, new_id, side, price, quantity)};
}

// GTC limit orders only, written against the v1 request shape: crossing and
// non-crossing orders, sweeps across levels, partial fills on both sides,
// cancels of front/middle/back, a duplicate id, and a few rejections.
inline std::vector<Operation> mixed_script() {
    return {
        submit_op(1, Side::Buy, 50, 100),
        submit_op(2, Side::Buy, 49, 50),
        submit_op(3, Side::Buy, 50, 30),
        submit_op(4, Side::Sell, 52, 80),
        submit_op(5, Side::Sell, 51, 40),
        cancel_op(2),
        submit_op(6, Side::Sell, 50, 60),
        submit_op(7, Side::Buy, 52, 200),
        submit_op(8, Side::Buy, 48, 70),
        cancel_op(8),
        submit_op(9, Side::Sell, 47, 25),
        submit_op(10, Side::Sell, 55, 90),
        submit_op(11, Side::Buy, 55, 45),
        submit_op(12, Side::Buy, 0, 10),
        submit_op(13, Side::Sell, 60, 0),
        cancel_op(999),
        submit_op(14, Side::Sell, 60, 35),
        submit_op(14, Side::Sell, 61, 15),
        submit_op(15, Side::Buy, 60, 20),
        cancel_op(14),
        submit_op(16, Side::Buy, 100, 500),
        submit_op(17, Side::Sell, 30, 500),
        submit_op(16, Side::Buy, 50, 0),
        submit_op(18, Side::Buy, 50, MaxQuantity + 1),
        submit_op(19, Side::Buy, MaxPrice + 1, 10),
    };
}

// Every order type, time in force and replace path at least once: IOC and FOK
// that fill, partly fill and find nothing; market orders that sweep and that
// meet an empty side; replaces that keep and lose priority, including ones of
// a partially executed order and one that crosses; and the replace and submit
// rejections.
inline std::vector<Operation> lifecycle_script() {
    return {
        limit(1, Side::Sell, 101, 30, Gtc),
        limit(2, Side::Sell, 102, 40, Gtc),
        limit(3, Side::Sell, 102, 20, Gtc),
        limit(4, Side::Buy, 99, 50, Gtc),
        limit(5, Side::Buy, 98, 60, Gtc),
        limit(6, Side::Buy, 100, 10, Ioc),
        limit(7, Side::Buy, 101, 10, Ioc),
        limit(8, Side::Buy, 102, 200, Fok),
        limit(9, Side::Buy, 101, 21, Fok),
        limit(10, Side::Buy, 102, 30, Fok),
        market(11, Side::Sell, 70, Ioc),
        market(12, Side::Sell, 500, Fok),
        replace_op(2, 20, Side::Sell, 102, 25),
        replace_op(3, 21, Side::Sell, 102, 20),
        replace_op(5, 22, Side::Buy, 98, 90),
        replace_op(20, 23, Side::Sell, 97, 30),
        replace_op(20, 24, Side::Sell, 102, 10),
        replace_op(21, 4, Side::Sell, 102, 10),
        replace_op(21, 25, Side::Buy, 102, 10),
        replace_op(21, 26, Side::Sell, 102, 0),
        ReplaceOp{ReplaceRequest{21, limit(27, Side::Sell, 102, 10, Ioc)}},
        limit(28, Side::Buy, 102, 5, Gtc),
        replace_op(21, 29, Side::Sell, 102, 5),
        replace_op(21, 30, Side::Sell, 102, 16),
        market(31, Side::Buy, 1000, Ioc),
        market(32, Side::Buy, 10, Ioc),
        market(33, Side::Buy, 10, Fok),
        market(34, Side::Buy, 10, Gtc),
        OrderRequest{.id = 35,
                     .side = Side::Buy,
                     .price = 100,
                     .quantity = 10,
                     .type = OrderType::Market,
                     .time_in_force = Ioc},
        OrderRequest{.id = 36, .side = Side::Buy, .price = std::nullopt, .quantity = 10},
        OrderRequest{.id = 37, .side = Side{}, .price = 100, .quantity = 10},
        cancel_op(6),
        cancel_op(8),
        cancel_op(22),
        limit(6, Side::Buy, 90, 10, Gtc),
    };
}

// Most submissions carry a fresh id: an id is spent permanently, so a pool of
// recycled ones would degenerate into nothing but duplicate rejections.
// Duplicates, malformed requests, cancels and replaces are mixed in at rates
// that still leave matching the majority of the work.
//
// Replaces are built from what the generator itself sent: it remembers each
// GTC order's side, price and quantity, so it can aim for the same price (a
// priority-keeping amend) or a different one (a priority-losing amend). It does
// not know which orders are still live or how much each has executed, which is
// what makes unknown originals and amends below the executed quantity turn up
// at a real rate.
//
// Reproducibility caveat: mt19937 is bit-portable, but what
// uniform_int_distribution makes of it is implementation-defined, so a seed
// names one script per standard library, not one script everywhere. Every test
// stays self-consistent either way; only reproducing a failing seed across
// standard libraries is affected.
inline std::vector<Operation> random_script(std::uint32_t seed, std::size_t length) {
    struct Sent {
        std::uint64_t id;
        Side side;
        std::int64_t price;
        std::int64_t quantity;
    };

    std::mt19937 rng{seed};
    auto uniform = [&rng](std::int64_t low, std::int64_t high) {
        return std::uniform_int_distribution<std::int64_t>{low, high}(rng);
    };

    std::vector<Operation> script;
    std::vector<std::uint64_t> issued;
    std::vector<Sent> sent_gtc;
    std::uint64_t next_id = 1;

    // Orders the generator itself cancelled or replaced are no longer worth
    // amending; fills it cannot see still leave some originals unknown.
    auto forget = [&sent_gtc](std::uint64_t id) {
        std::erase_if(sent_gtc, [id](const Sent& order) { return order.id == id; });
    };

    // Recent orders are the likeliest to be live, so half the picks come from
    // the last few.
    auto pick_recent = [&](const auto& pool) {
        const auto size = static_cast<std::int64_t>(pool.size());
        const std::int64_t low = uniform(0, 1) == 0 ? std::max<std::int64_t>(0, size - 6) : 0;
        return pool[static_cast<std::size_t>(uniform(low, size - 1))];
    };

    while (script.size() < length) {
        const std::int64_t action = uniform(0, 99);
        const Side side = uniform(0, 1) == 0 ? Side::Buy : Side::Sell;
        const std::int64_t price = uniform(45, 55);
        const std::int64_t quantity = uniform(1, 50);

        // ~18%: withdraw an id already issued.
        if (action < 18 && !issued.empty()) {
            const std::uint64_t cancelled = pick_recent(issued);
            script.emplace_back(cancel_op(cancelled));
            forget(cancelled);
            continue;
        }

        // ~4%: re-use a spent id, on any order type.
        if (action < 22 && !issued.empty()) {
            const std::uint64_t spent = pick_recent(issued);
            script.emplace_back(uniform(0, 1) == 0 ? limit(spent, side, price, quantity, Ioc)
                                                   : market(spent, side, quantity, Fok));
            continue;
        }

        // ~6%: a malformed request, sometimes faulty in several fields at
        // once. The id is deliberately the next fresh one and is not recorded
        // as issued, so the following submit reuses it -- pinning that a
        // rejected submission spends no id.
        if (action < 28) {
            OrderRequest bad = limit(next_id, side, price, quantity, Gtc);
            switch (uniform(0, 10)) {
                case 0: bad.quantity = 0; break;
                case 1: bad.quantity = -quantity; break;
                case 2: bad.quantity = MaxQuantity + 1; break;
                case 3: bad.price = MaxPrice + 1; break;
                case 4: bad.side = Side{}; break;
                case 5: bad = market(next_id, side, quantity, Gtc); break;
                case 6:
                    bad = market(next_id, side, quantity, Ioc);
                    bad.price = price;
                    break;
                case 7: bad.price = std::nullopt; break;
                case 8: bad.time_in_force = static_cast<TimeInForce>(9); break;
                case 9: bad.type = OrderType{}; break;
                default:
                    bad.side = Side{};
                    bad.price = std::nullopt;
                    bad.quantity = 0;
                    break;
            }
            script.emplace_back(bad);
            continue;
        }

        // ~14%: cancel/replace -- keeping priority, losing it, crossing, and
        // each way of being rejected.
        if (action < 42 && !sent_gtc.empty()) {
            // Mostly a recent order priced on its own side of the band, which
            // is the likeliest kind to be resting still.
            const auto passive = [](const Sent& order) {
                return order.side == Side::Buy ? order.price <= 50 : order.price >= 50;
            };
            std::vector<Sent> candidates;
            for (auto it = sent_gtc.rbegin(); it != sent_gtc.rend() && candidates.size() < 3;
                 ++it) {
                if (passive(*it)) {
                    candidates.push_back(*it);
                }
            }
            const Sent original = uniform(0, 3) != 0 && !candidates.empty()
                                      ? pick_recent(candidates)
                                      : pick_recent(sent_gtc);

            // Half the time, first trade part of the original away, so the
            // amend acts on an order that has already executed.
            if (uniform(0, 1) == 0) {
                const std::uint64_t taker = next_id++;
                issued.push_back(taker);
                script.emplace_back(
                    limit(taker, opposite(original.side), original.price,
                          uniform(1, std::max<std::int64_t>(1, original.quantity - 1)), Ioc));
            }

            const std::uint64_t new_id =
                uniform(0, 19) == 0 && !issued.empty() ? pick_recent(issued) : next_id;

            Sent replacement = original;
            replacement.id = new_id;

            switch (uniform(0, 13)) {
                case 0:
                case 1:
                case 2: replacement.quantity = uniform(1, original.quantity); break;
                case 3: break;
                case 4:
                case 5: replacement.quantity = original.quantity + uniform(1, 30); break;
                case 6:
                case 7:
                    replacement.price += (uniform(0, 1) == 0 ? -1 : 1) * uniform(1, 4);
                    replacement.quantity = uniform(1, 60);
                    break;
                case 8:
                case 9:
                case 10:
                case 11:
                case 12:
                    // To the far edge of the band, so it crosses whatever the
                    // other side holds.
                    replacement.price =
                        original.side == Side::Buy ? uniform(55, 60) : uniform(40, 45);
                    replacement.quantity = uniform(1, 60);
                    break;
                default:
                    replacement.side = original.side == Side::Buy ? Side::Sell : Side::Buy;
                    break;
            }

            OrderRequest request =
                limit(new_id, replacement.side, replacement.price, replacement.quantity, Gtc);
            switch (uniform(0, 19)) {
                case 0: request.time_in_force = Fok; break;
                case 1:
                    request = market(new_id, replacement.side, replacement.quantity, Ioc);
                    break;
                case 2: request.time_in_force = std::nullopt; break;
                default: break;
            }

            script.emplace_back(ReplaceOp{ReplaceRequest{original.id, request}});
            forget(original.id);
            if (new_id == next_id) {
                ++next_id;
                issued.push_back(new_id);
                sent_gtc.push_back(replacement);
            }
            continue;
        }

        const std::uint64_t id = next_id++;
        issued.push_back(id);

        if (action < 50) {
            script.emplace_back(limit(id, side, price, quantity, Ioc));
        } else if (action < 58) {
            // Sized past what one or two levels usually hold, so a good share
            // of these are unfillable.
            script.emplace_back(limit(id, side, price, uniform(1, 120), Fok));
        } else if (action < 63) {
            script.emplace_back(market(id, side, quantity, uniform(0, 3) == 0 ? Fok : Ioc));
        } else if (action < 65) {
            // The caller-facing default: a market order without a time in
            // force is IOC.
            OrderRequest request = market(id, side, quantity, Ioc);
            request.time_in_force = std::nullopt;
            script.emplace_back(request);
        } else {
            // Half explicit GTC, half the v1 shape that omits it.
            script.emplace_back(uniform(0, 1) == 0 ? limit(id, side, price, quantity, Gtc)
                                                   : OrderRequest{id, side, price, quantity});
            sent_gtc.push_back(Sent{id, side, price, quantity});
        }
    }

    script.erase(script.begin() + static_cast<std::ptrdiff_t>(length), script.end());
    return script;
}

} // namespace ome::test_support
