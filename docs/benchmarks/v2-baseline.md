# v2 performance baseline

How long one call to the v2 engine takes, before any optimization. v3 changes are
compared against these numbers.

A typical call takes 110 ns to 1.7 µs with 1,000 live orders, and 351 ns to 2.7 µs
with 100,000. The main problem is a rare stall: when the set of accepted order ids
is resized, one call takes about 60 ms and everything behind it waits.

## Setup

| | |
|---|---|
| Machine | laptop, AMD Ryzen 7 5800H (8 cores, 16 MB L3), 64 GB DDR4-3200 |
| OS | Windows 10 Pro 22H2, build 19045, Ultimate Performance power plan |
| Compiler | MSVC 19.51.36248, `/O2 /Ob2 /DNDEBUG /EHsc /MD`, `/std:c++latest` |
| Code | commit `263e955`, preset `bench` |
| Process | one thread pinned to logical processor 2, high priority |
| Recorded | 2026-12-30, other applications closed |

## Method

- Service time is the time inside the call. Response time starts when the call was
  due, so it includes waiting behind earlier calls.
- One operation is due every 2,000 ns, whether or not the engine has kept up.
- Time comes from the CPU's time-stamp counter. It moves in 10 ns steps, and an
  empty measurement reads about 20 ns, which is not subtracted.
- A run fills the book, warms up with 1,000,000 operations, then measures
  1,000,000 more. The deep book needs about 800,000 to settle.
- Operations come from seed 20261227. Every result is checked after the clock
  stops, so a killed order cannot count as a fill.
- There are 10 runs per book. Tables show the median run for each statistic.

| | Shallow book | Deep book |
|---|---:|---:|
| Live orders | 1,000 | 100,000 |
| Bid / ask levels in use, start | 33 / 43 | 323 / 336 |
| Bid / ask levels in use, end | 36 / 41 | 319 / 349 |
| Engine busy | 21.5% | 33.5% |

The mix is 54% resting submits, 4% that take 1 maker, 2% that sweep 10 makers, 30%
cancels, 5% replaces that keep their place and 5% that lose it. Submits that trade
are a random mix of limit GTC, IOC and FOK, and market IOC and FOK.

## Service time

Shallow book:

| Operation | p50 (ns) | p99 (ns) | p99.9 (ns) | max |
|---|---:|---:|---:|---:|
| Submit that rests | 391 | 892 | 1,743 | 60 ms |
| Take 1 maker | 391 | 852 | 1,613 | 39 µs |
| Sweep 10 makers | 1,673 | 2,645 | 7,304 | 33 µs |
| Cancel | 110 | 190 | 852 | 25 µs |
| Replace, keeps place | 291 | 761 | 1,533 | 34 µs |
| Replace, moves | 481 | 982 | 1,904 | 35 µs |

Deep book:

| Operation | p50 (ns) | p99 (ns) | p99.9 (ns) | max |
|---|---:|---:|---:|---:|
| Submit that rests | 591 | 1,162 | 2,405 | 59 ms |
| Take 1 maker | 521 | 982 | 2,114 | 40 µs |
| Sweep 10 makers | 2,665 | 4,839 | 12,143 | 39 µs |
| Cancel | 351 | 862 | 1,844 | 41 µs |
| Replace, keeps place | 451 | 972 | 2,084 | 40 µs |
| Replace, moves | 892 | 1,623 | 3,547 | 42 µs |

## Response time

At p50, response time is 13 to 29 ns above service time. The tail is the same for
every operation, because they all wait behind the same stall:

| | p99 | p99.9 | max |
|---|---:|---:|---:|
| Shallow book | 44 ms | 58 ms | 60 ms |
| Deep book | 46 ms | 58 ms | 59 ms |

About 30,000 operations come due during a 60 ms stall, and more arrive while the
engine catches up. In the shallow book about 38,000 calls are late, nearly 4% of
the run. The worst 1% therefore all wait behind the stall.

## The stall

The engine keeps every id it has ever accepted in a `std::unordered_set`. When the
table is full, one insert moves all ids to a larger table. A separate probe timed
the resizes:

| Accepted ids | 131,073 | 262,145 | 524,289 | 1,048,577 | 2,097,153 | 4,194,305 |
|---|---:|---:|---:|---:|---:|---:|
| Stall | 4 ms | 12 ms | 30 ms | 63 ms | 143 ms | 282 ms |

The set is never pruned, so the stall keeps growing for as long as the engine runs.
Each measured run contains one resize, at 1,048,577 ids. A longer run would show a
larger max.

## Predictions

Estimated on 2026-12-28 from the code, before measuring the engine:

```
p50 = 40 ns + 30 ns x heap calls + 90 ns x far reads
p99 = 2.5 x p50, or 2 x p50 for the sweep
```

A heap call is one allocation or free. A far read is data expected to come from
main memory. The 40 ns covers the timer and ordinary work.

| Operation | Heap calls | Far reads, shallow | Far reads, deep |
|---|---:|---:|---:|
| Submit that rests | 3 | 2 | 4 |
| Take 1 maker | 4 | 2 | 5 |
| Sweep 10 makers | 34 | 2 | 22 |
| Cancel | 2 | 0 | 3 |
| Replace, keeps place | 1 | 2 | 5 |
| Replace, moves | 5 | 2 | 7 |

Predicted → measured service time, in ns:

| Operation | Shallow p50 | Shallow p99 | Deep p50 | Deep p99 |
|---|---:|---:|---:|---:|
| Submit that rests | 310 → 391 | 775 → 892 | 490 → 591 | 1,225 → 1,162 |
| Take 1 maker | 340 → 391 | 850 → 852 | 610 → 521 | 1,525 → 982 |
| Sweep 10 makers | 1,240 → 1,673 | 2,500 → 2,645 | 3,040 → 2,665 | 6,100 → 4,839 |
| Cancel | 100 → 110 | 250 → 190 | 370 → 351 | 925 → 862 |
| Replace, keeps place | 250 → 291 | 625 → 761 | 520 → 451 | 1,300 → 972 |
| Replace, moves | 370 → 481 | 925 → 982 | 820 → 892 | 2,050 → 1,623 |

- Cancel is the fastest operation in both books, as predicted.
- A shallow sweep costs 4.3 times a single take. The prediction was about 4.
- The deep book slows cancel down the most, 3.2 times against a predicted 3.7.
- The last prediction is untested: that the id set makes up over half of a shallow
  resting submit's memory cost.

The shallow book was slower than predicted for every operation, by up to 35% at p50.
The predictions assumed a warmup of 100,000 operations. The deep book had not
settled by then, so that recording was discarded and the warmup made longer. The
larger id set may explain part of the gap, but this has not been tested.

## Noise

A second recording of the same program ([`v2-repeat.csv`](v2-repeat.csv)) differed
by up to 2.8% at p50, 7.9% at p99 and 8.1% at p99.9. The discarded recording and its
repeat differed by up to 17.7% at p99.9. Doubling the largest differences gives the
smallest change worth believing:

| p50 | p99 | p99.9 |
|---:|---:|---:|
| 6% | 16% | 35% |

The change must also be more than one 10 ns clock step. These limits only hold
within one session: with other applications open, p50 was up to 43% slower. Compare
versions by alternating the old and new programs in the same session.

Run 1 of the deep book was disturbed (38% busy) and is kept in the results. In every
other run, p50 stayed within 5% of the median.

## Limitations

- On a Windows laptop, a max of tens of µs is probably the operating system. Turbo
  boost was not controlled.
- The sweep's p99.9 rests on 20 calls per run.
- Orders all have the same size, ids are sequential, and the price does not drift.
- Freeing the returned result is not timed.

## Reproducing

From an x64 Native Tools prompt, with other applications closed:

```
cmake --preset bench
cmake --build --preset bench
build\bench\bench\latency_benchmark.exe --csv results.csv
```

Every run, with its minimum and all response times, is in
[`v2-baseline.csv`](v2-baseline.csv).
