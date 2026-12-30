# Order Matching Engine

[![CI](https://github.com/oleksii-hub/order-matching-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/oleksii-hub/order-matching-engine/actions/workflows/ci.yml)

A single-instrument **central limit order book (CLOB)** in modern C++. It accepts
buy and sell limit and market orders, matches them by **price-time priority**,
and reports the resulting trades — the core mechanism every exchange is built
around.

This is a learning project focused on clean, testable systems-level C++. The
authoritative description of the engine's behavior is
[`docs/spec.md`](docs/spec.md) (v1), amended by
[`docs/spec-v2.md`](docs/spec-v2.md); the code is implemented and reviewed
against them.

## What it does

- Matches incoming orders against the opposite side of the book, best price
  first and FIFO within a price level.
- Executes at the resting (maker) order's price, so price improvement goes to
  the aggressor.
- Handles partial fills without disturbing a resting order's queue position, and
  rests any unfilled remainder.
- Supports good-till-cancel, immediate-or-cancel and fill-or-kill orders, and
  market orders, which take liquidity and never rest.
- Cancels a live order by id without scanning the book — an id index reaches it
  directly — and reports the quantity withdrawn.
- Replaces a live order atomically. A replace that keeps the price and does not
  increase the quantity keeps the order's place in the queue; any other replace
  is a cancel followed by a new submission. The result says which happened.
- Answers every submission with an explicit result — the trades, the outcome
  (rested / partially filled / fully filled / killed) and the quantities left
  resting and killed. Invalid input comes back as a rejection reason; nothing is
  ever thrown.
- Range-checks price and quantity at the boundary, bounds the number of live
  orders, and rejects any order id the engine has accepted before, whether or
  not that order is still live. The live-order bound defaults to `MaxLiveOrders`
  and can be set lower through `EngineConfig` when the engine is constructed,
  never higher.

The engine is deliberately scoped to the matching core: single-threaded, one
instrument, no participant identity. Optimization, concurrency, persistence,
venue rules and networking are deferred to later versions — see
[`docs/spec-v2.md`](docs/spec-v2.md) §11.

## Performance

Time spent inside one call, before any optimization. p50 / p99 in ns, median of
10 runs on a Ryzen 7 5800H laptop with Windows 10 and MSVC:

| Operation            | 1,000 live orders | 100,000 live orders |
|----------------------|------------------:|--------------------:|
| Submit that rests    |         391 / 892 |         591 / 1,162 |
| Take 1 maker         |         391 / 852 |           521 / 982 |
| Sweep 10 makers      |     1,673 / 2,645 |       2,665 / 4,839 |
| Cancel               |         110 / 190 |           351 / 862 |
| Replace, keeps place |         291 / 761 |           451 / 972 |
| Replace, moves       |         481 / 982 |         892 / 1,623 |

Rarely, a call stalls while the set of accepted ids is resized, which delays
every operation queued behind it. The set never shrinks and each resize takes
about twice as long as the one before: about 30 ms at half a million accepted
ids and 280 ms at four million.
[`docs/benchmarks/v2-baseline.md`](docs/benchmarks/v2-baseline.md) has the
method, the full distributions, response times and the limitations.

## Requirements

- A **C++23** compiler with explicit object parameters ("deducing this") and a
  standard library with `std::expected` and its monadic operations: **GCC 14+**,
  **Clang 19+**, or **MSVC 19.36+** (VS 2022 17.6)
- **CMake ≥ 3.24** and **Ninja**
- Network access on first configure (GoogleTest is fetched automatically)
- For formatting and static analysis: Python, then
  `pip install -r requirements-dev.txt`. It pins clang-format and clang-tidy to
  the exact versions CI uses, since both tools change their output between
  releases. To upgrade, bump the pins and reformat in the same commit.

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

A sixth preset, `bench`, builds the performance measurement programs in `bench/`
with the `release-noassert` settings. It has no test preset:

```bash
cmake --preset bench
cmake --build --preset bench
./build/bench/bench/timer_check
./build/bench/bench/latency_benchmark --csv results.csv
```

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

**The `noexcept` rule.** Every function in `src/` is `noexcept`, and so is every
callback the engine accepts (`LevelVisitor` requires it). Special members a class
declares as defaulted are written `noexcept = default`. Lambdas local to a
function are covered by the function that encloses them.

The reason is that the engine gives no exception-safety guarantee: an allocation
failure halfway through a match leaves the book half-updated, so no exception may
ever leave a function, whatever the consumer's build. `noexcept` turns that into
termination at the point of failure, which the error model already requires.
Marking only the functions that cannot allocate was rejected: nothing can check
it, so it would drift. The explicit `noexcept = default` matters because MSVC's
node-based containers are not nothrow-constructible or nothrow-movable, so an
inherited specification would differ between standard libraries.

### Warnings

Warnings are on at a high level everywhere and are fatal only in the `ci`
preset. `-Werror` in the default build would let a newer compiler break the
build for someone who changed nothing, so it is opt-in:

```bash
cmake --preset ci && cmake --build --preset ci && ctest --preset ci
```

### Continuous integration

[`.github/workflows/ci.yml`](.github/workflows/ci.yml) runs seven jobs on every
push and pull request. They are separate jobs rather than steps, so a failure
names the property that broke:

| Job                | What only it can catch                                     |
|--------------------|------------------------------------------------------------|
| `ci`               | undefined behaviour, memory errors, any new warning         |
| `debug`            | plain correctness, on the fastest path to a result          |
| `release-noassert` | logic that only held because an assertion propped it up, and bugs that appear only under `-O2` |
| `bench`            | a benchmark that no longer builds or runs; never a slow one |
| `clang-format`     | formatting drift                                            |
| `clang-tidy`       | bug patterns, naming drift, and misuse the compiler accepts |
| `headers`          | a header leaning on includes its first includer happened to pull in |

## Layout

```
src/
  core/         value types and the strong-id template (Order, Trade, Price,
                Quantity, Side, OrderType, TimeInForce, OrderId, TradeId)
                — header-only
  api/          what crosses the engine's boundary: OrderRequest,
                ReplaceRequest, SubmitResult, ReplaceResult, OrderSnapshot,
                OrderError, EngineConfig, and the MaxPrice / MaxQuantity /
                MaxLiveOrders limits
  book/         OrderBook, PriceLevel — the book's state
  matching/     MatchingEngine — the matching logic
  validation/   boundary input validation
  inspection/   read-only book views for tests and diagnostics
  diagnostics/  the OME_ASSERT macro
bench/          performance measurement programs, never linked into the engine
tests/          GoogleTest suites, one file per behavior domain
docs/spec.md    the v1 product specification (source of truth)
docs/spec-v2.md the v2 amendments to it
docs/primers/   background notes written before the code they explain
docs/benchmarks/ recorded measurements and how they were made
```

Everything lives in the `ome` namespace. Dependency direction is
`matching → {book, validation} → api → core`, with `inspection → book`; nothing
depends on `matching` or `inspection`, and `diagnostics` is available to all.

`api/` is the only directory a consumer needs to read. Including
`matching/matching_engine.hpp` is sufficient to use the engine — it pulls in
every type its own signatures mention.
