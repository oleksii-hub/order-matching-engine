# Order Matching Engine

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
- Reports trades via an explicit result type — invalid input is rejected, never
  thrown.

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
older than 14, the build selects the newest `g++-N` it finds on `PATH`. This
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

A `release` preset is also available. Build output goes to `build/<preset>/`.

### Assertions

Internal invariants are guarded by `OME_ASSERT`, which is **on in every preset**,
Release included. That is deliberate: `NDEBUG` is the wrong switch for a build
that runs the test suite, because with assertions compiled out every invariant
guard and every death test silently disappears while the suite still reports
green. `OME_FORCE_ASSERTS` (default `ON`) overrides `NDEBUG`.

The `release-noassert` preset turns it off.

## Layout

```
src/
  core/        value types (Order, Trade, Price, Quantity, Side, ids) — header-only
  request/     boundary types crossing the API (OrderRequest, OrderError)
  book/        OrderBook, PriceLevel — the book's state
  matching/    MatchingEngine — the matching logic
  validation/  boundary input validation
  utils/       assert macro, strong-id template
tests/         GoogleTest suites, one file per behavior domain
docs/spec.md   the v1 product specification (source of truth)
```

Everything lives in the `ome` namespace. Dependency direction is
`matching → book → core`, with `validation → request → core`; nothing depends on
`matching`, and `utils` is available to all.
