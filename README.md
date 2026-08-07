# Order Matching Engine

[![CI](https://github.com/oleksii-hub/order-matching-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/oleksii-hub/order-matching-engine/actions/workflows/ci.yml)

A single-instrument **central limit order book (CLOB)** in modern C++. It accepts
buy and sell limit orders, matches them by **price-time priority**, and reports
the resulting trades — the core mechanism every exchange is built around.

This is a learning project focused on clean, testable systems-level C++. The
authoritative description of v1 behavior is [`docs/spec.md`](docs/spec.md); the
code is implemented and reviewed against it.

## What it does

- Matches incoming orders against the opposite side of the book, best price
  first and FIFO within a price level.
- Executes at the resting (maker) order's price, so price improvement goes to
  the aggressor.
- Handles partial fills without disturbing a resting order's queue position, and
  rests any unfilled remainder.
- Cancels a live order by id without scanning the book — an id index reaches it
  directly — and reports the quantity withdrawn.
- Answers every submission with an explicit result — the trades, the outcome
  (rested / partially filled / fully filled) and the quantity left resting.
  Invalid input comes back as a rejection reason; nothing is ever thrown.
- Range-checks price and quantity at the boundary, and rejects any order id the
  engine has accepted before, whether or not that order is still live.

v1 is deliberately scoped to the matching core. Market/IOC/FOK orders,
cancel/replace, multiple instruments, persistence, and networking are out of
scope — see [`docs/spec.md`](docs/spec.md) §10.

## Requirements

- A **C++23** compiler with support for explicit object parameters ("deducing
  this"): **GCC 14+**, **Clang 18+**, or **MSVC 19.32+** (VS 2022 17.2)
- **CMake ≥ 3.24** and **Ninja**
- Network access on first configure (GoogleTest is fetched automatically)

On Ubuntu 24.04 the default `c++` is GCC 13, which cannot build this project —
it predates explicit object parameters. Installing a newer GCC is enough:

```bash
sudo apt install g++-14
```

Configuring picks it up automatically: on Linux, if the default `c++` is a GCC
older than 14, the build selects the newest supported `g++-N` (currently 14–17)
it finds on `PATH`. This
keeps IDEs working, since they invoke CMake without a `CXX` environment
variable and would otherwise get the unusable system default. Setting `CXX` or
`-DCMAKE_CXX_COMPILER` explicitly always overrides the choice.

## Build & test

The project ships CMake presets. From the repository root:

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

To run under AddressSanitizer + UndefinedBehaviorSanitizer:

```bash
cmake --preset asan
cmake --build --preset asan
ctest --preset asan
```

Five presets exist — `debug`, `asan`, `ci`, `release`, `release-noassert` — each
available as a configure, build and test preset. Build output goes to
`build/<preset>/`. See below for what `ci` and `release-noassert` are for.

### Assertions

Internal invariants are guarded by `OME_ASSERT`, which is **on in every preset**,
Release included. That is deliberate: `NDEBUG` is the wrong switch for a build
that runs the test suite, because with assertions compiled out every invariant
guard and every death test silently disappears while the suite still reports
green. `OME_FORCE_ASSERTS` (default `ON`) overrides `NDEBUG`.

The `release-noassert` preset turns it off.

### Exceptions

The engine neither throws nor catches, and nothing in it depends on unwinding:
an invalid request comes back as a value, and allocation failure terminates
rather than being reported. The `ome_core_noexcept` target proves that by
compiling the library with `-fno-exceptions` on every build — compile-only,
never linked. `ome_core` itself is built with the toolchain defaults, because
whether exceptions are enabled is the consumer's call, not the library's.

### Warnings

Warnings are on at a high level everywhere and are fatal only in the `ci`
preset. `-Werror` in the default build would let a newer compiler break the
build for someone who changed nothing, so it is opt-in:

```bash
cmake --preset ci && cmake --build --preset ci && ctest --preset ci
```

### Continuous integration

[`.github/workflows/ci.yml`](.github/workflows/ci.yml) runs five jobs on every
push and pull request. They are separate jobs rather than steps, so a failure
names the property that broke:

| Job                | What only it can catch                                     |
|--------------------|------------------------------------------------------------|
| `ci`               | undefined behaviour, memory errors, any new warning         |
| `debug`            | plain correctness, on the fastest path to a result          |
| `release-noassert` | logic that only held because an assertion propped it up, and bugs that appear only under `-O2` |
| `clang-format`     | formatting drift                                            |
| `headers`          | a header leaning on includes its first includer happened to pull in |

## Layout

```
src/
  core/         value types and the strong-id template (Order, Trade, Price,
                Quantity, Side, OrderId, TradeId) — header-only
  api/          what crosses the engine's boundary: OrderRequest, SubmitResult,
                OrderError, and the MaxPrice / MaxQuantity limits
  book/         OrderBook, PriceLevel — the book's state
  matching/     MatchingEngine — the matching logic
  validation/   boundary input validation
  diagnostics/  the OME_ASSERT macro
tests/          GoogleTest suites, one file per behavior domain
docs/spec.md    the v1 product specification (source of truth)
```

Everything lives in the `ome` namespace. Dependency direction is
`matching → {book, validation, api} → core`; nothing depends on `matching`, and
`diagnostics` is available to all.

`api/` is the only directory a consumer needs to read. Including
`matching/matching_engine.hpp` is sufficient to use the engine — it pulls in
every type its own signatures mention.
