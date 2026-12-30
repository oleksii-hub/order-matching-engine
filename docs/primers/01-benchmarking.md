# Primer 01 — Benchmarking and latency measurement

**For:** [`spec-v2.md`](../spec-v2.md) §10 · **Prerequisite for:** all of v3

This primer explains the concepts behind v2's measurement requirements. It is
about *methodology*, not about this engine's implementation — nothing here tells
you how to build the harness, only what a trustworthy measurement is and which
mistakes silently produce untrustworthy ones.

Read it before writing the harness. Most benchmarking errors are invisible: the
program runs, prints a number, and the number is wrong.

---

## 1. Latency, not throughput

**Throughput** is operations per second. **Latency** is how long one operation
took. They are not two views of the same thing, and for a matching engine only
the second one is the product.

Consider two engines, each handling 1,000,000 orders/second:

- Engine A: every order takes 1µs.
- Engine B: 999,999 orders take 0.5µs, and one takes 500ms.

Identical throughput. Engine B is unusable — during that half-second stall the
market moved, and every order queued behind it is now priced against stale
information. A trading system's cost is dominated by the *worst* orders, not the
average ones.

So: measure per-operation latency, and treat the distribution as the result.

## 2. Why the mean lies

Latency distributions are **long-tailed**: a dense cluster of fast operations,
plus a thin tail of slow ones stretching far to the right. The mean sits in a
gap where almost no operation actually landed, so it describes nothing.

Report **percentiles** instead. p99 = "99% of operations were at least this
fast"; equivalently, the worst 1% were slower.

| | Reading it |
|---|---|
| **p50** (median) | The typical call. Useful sanity check, weak signal. |
| **p99** | The first real target. |
| **p99.9** | Where allocator slow paths, page faults and cache effects show up. |
| **max** | The single worst call in the run — the jitter story. |

Why the tail matters more than it looks: a client action often costs *several*
engine operations. If one user request triggers 10 operations, the chance that
at least one lands in the slow 1% is `1 − 0.99¹⁰ ≈ 9.6%`. Your p99 becomes
roughly one user in ten. Tail latency amplifies through composition, which is
why p99.9 is a normal target rather than paranoia.

**Never** report a mean as the headline. Reporting it alongside percentiles is
fine — a mean far above p50 is itself a useful signal that the tail is heavy.

## 3. Coordinated omission

This is the error that makes benchmarks look good while the system is bad, and
the one worth understanding most precisely.

**The naive loop:**

```
for each order:
    t0 = now()
    engine.submit(order)
    t1 = now()
    record(t1 - t0)
```

The bug: if `submit` stalls, the loop doesn't start the next operation until the
stall ends. The operations that *should have been issued during the stall* are
never issued late — they're simply issued after, on time, and recorded as fast.
The benchmark politely waits for the system to recover, then resumes measuring
its best behavior.

**Worked example.** You intend to issue one order every 1µs, 1,000,000 orders
total. Operation #500 takes 100µs.

- *Naive timing*: one sample of 100µs, 999,999 samples of ~0.5µs. p99 ≈ 0.5µs.
  Looks excellent.
- *Reality*: during that 100µs stall, 100 orders should have been issued. Each
  waited — the last of them for ~100µs before it even started. Those queueing
  delays are real latency a client would experience, and the naive loop recorded
  none of them.

**The fix** is to measure against an *intended schedule*. Decide the arrival rate
up front, compute when each operation *should* start, and measure from that
intended time to completion — not from when you actually got around to it:

```
intended = start + i * interval
... issue operation i, wait for completion ...
record(now() - intended)      # not (now() - actual_start)
```

Now a stall charges every operation queued behind it, which is what a client
sees.

**The honest nuance.** There are two different quantities here:

- **Service time** — how long the operation itself took, ignoring queueing. The
  naive loop measures this correctly.
- **Response time** — how long from when the operation *should* have started
  until it finished. This includes queueing delay, and it's what a client
  experiences.

Neither is wrong; reporting one while implying the other is. Coordinated
omission is specifically the error of measuring service time and calling it
response time. Spec §10 requires the intended-schedule approach, so the harness
reports **response time** — say so explicitly in the baseline.

## 4. Getting a trustworthy timestamp

Three properties matter: **resolution** (smallest distinguishable interval),
**overhead** (cost of reading it), and **monotonicity** (never goes backwards).

- **`std::chrono::steady_clock`** — monotonic by definition and portable. On
  Windows it's backed by `QueryPerformanceCounter`, typically with 100ns
  resolution: too coarse for operations that take a few hundred nanoseconds.
- **`rdtsc` / `rdtscp`** — reads the CPU's time-stamp counter directly. The
  counter does not always move one tick at a time: on this project's Ryzen it
  advances in 10ns steps, and an empty measurement reads about 20ns. Measure
  both on your machine (`timer_check` does). On any modern CPU it's *invariant*
  (constant rate regardless of frequency scaling), so it's usable — but you must
  calibrate ticks to nanoseconds yourself, and it needs care around instruction
  reordering (`rdtscp` and/or a fence, or the CPU may execute your timed work
  outside the timed region).

**The overhead question that decides which you need:** if one operation takes
~500ns and the clock costs ~25ns, you have 5% measurement error — acceptable. If
the operation takes ~20ns, the clock dominates and you're measuring the clock.
The fix in that case is **batch timing**: time 1000 iterations and divide. But
note the tradeoff — batching destroys the distribution, giving you only a mean.
You cannot get both per-operation percentiles and negligible overhead on a 20ns
operation; pick which question you're answering.

For this engine, a typical `cancel` takes about 110ns and a resting `submit`
about 390ns with a small book. `steady_clock` on Windows would round both to its
100ns steps, so the harness times each operation with the time-stamp counter.

## 5. What the compiler does to your benchmark

An optimizer that can prove a result is unused will delete the work that
produced it. A benchmark whose loop body has no observable effect can compile to
nothing, and you'll measure an empty loop — often reported proudly as a
suspiciously round sub-nanosecond number.

Defenses:

- **Consume the result.** Accumulate return values into a variable you print (or
  otherwise observe) after the loop.
- **Optimization barriers.** Google Benchmark provides `DoNotOptimize` /
  `ClobberMemory` for exactly this; if you hand-roll, you need the equivalent
  (an inline-asm barrier on GCC/Clang, a volatile sink on MSVC).
- **Sanity-check the magnitude.** If a book operation reports 0.3ns, it did not
  happen: that's roughly one cycle, less than a single cache miss.

**Related build traps:**

- **Never benchmark a Debug build.** Unoptimized STL containers are 10–100×
  slower and the ratios between alternatives are meaningless.
- **Never benchmark with sanitizers on.** ASan alone is ~2× and distorts memory
  behavior — which is precisely what v3 will be measuring.
- Your `release` preset (assertions **on**, per the README) is a defensible
  choice for the baseline, but `OME_ASSERT` costs something on the hot path.
  Whichever you pick, **record it with the numbers**, and use the same one for
  every future comparison. `release-noassert` is the more honest "how fast is
  the engine" number; `release` is the "how fast is what I actually ship"
  number. Consider recording both once, then standardising on one.

## 6. Warmup, and what you're warming

The first iterations of any benchmark are slower, for reasons worth naming
individually:

- **Cold instruction cache** — the code hasn't been fetched yet.
- **Cold data cache** — the book's memory isn't resident.
- **Untrained branch predictor** — the matching loop's branches mispredict until
  the CPU learns their pattern.
- **Cold page tables / lazy allocation** — freshly requested pages fault on first
  touch.
- **Allocator warmup** — early allocations grow the heap; later ones reuse it.

Run a discarded warmup phase before recording. But be aware of what that means:
you are choosing to measure **steady-state** performance. That's the right
choice for a matching engine, which runs all day — just know that you are now
blind to cold-start cost, which is a real (if less important) property.

Separately, spec §10 requires warming the *book* to a stated depth. This is a
different thing from warming the CPU, and both matter: `submit` against an empty
book and `submit` against a book with 10,000 resting orders exercise completely
different code paths and cache footprints. A benchmark that measures only the
empty-book case measures almost nothing about this engine.

## 7. Noise, and comparing two runs

A single benchmark run is a sample, not a fact. On a Windows laptop the sources
of variance are substantial:

- **Frequency scaling** — turbo boost early in a run, thermal throttling later.
  A long run can be measurably slower at the end for reasons unrelated to code.
- **Scheduler migration** — the OS moves your thread to another core; its caches
  are cold there.
- **Other processes** — everything else on the machine competes for cache and
  memory bandwidth.
- **Address-space layout** — allocation addresses differ between runs, changing
  cache-set conflicts. This alone can move results by a few percent.

Practical mitigations, roughly in order of payoff:

1. **Repeat the run** (5–10 times) and compare **medians of the per-run p99**.
   Never compare two single runs.
2. **Pin the thread** to one core (`SetThreadAffinityMask` on Windows) to stop
   migration.
3. **Raise process priority** — but not to realtime, which can starve the system.
4. **Close everything else**, especially browsers and IDEs.
5. Establish your **noise floor**: run the *same unchanged binary* twice and see
   how much the numbers differ. That spread is your resolution — any improvement
   smaller than it is not evidence of anything.

Step 5 is the one people skip, and it's the one that prevents you from spending
a weekend on a 3% "improvement" that was noise.

**On Windows specifically:** there's no `perf`, so hardware counters
(cache-misses, branch-misses) need Intel VTune, AMD µProf, or ETW-based tooling.
For v2 you don't need them — wall-clock percentiles are enough to establish a
baseline. You'll want them in v3, when the question becomes *why* something is
slow rather than *whether* it is.

## 8. Recording samples

You don't need HdrHistogram. Its purpose is recording latencies online in
bounded memory when you can't store every sample — which matters for a
production service running for days, not for a benchmark run.

For this harness, storing raw samples in a **preallocated** vector and sorting
afterwards is simpler and exact. Ten million `uint64_t` samples is 80MB — fine.

Two rules for the measurement loop:

- **Preallocate.** If the sample vector reallocates mid-run, you've injected an
  allocation into the thing you're measuring.
- **No work inside the timed region beyond the operation.** No formatting, no
  I/O, no logging, no percentile computation. Record a number; do everything
  else after the loop.

## 9. Designing the order flow

A benchmark measures whatever workload you give it, so the workload *is* the
experiment. For this engine the mix determines which paths you exercise:

- **Crossing vs non-crossing submits.** Non-crossing exercises insertion; crossing
  exercises the matching walk. A flow that is 99% non-crossing measures your
  insert path and calls it "submit latency."
- **Book depth and price dispersion.** Orders clustered at few prices produce
  deep levels (long FIFO queues); orders spread over many prices produce many
  levels (a deeper price map). These stress different structures — and in v3
  they will stress the *replacements* for those structures differently too.
- **Cancel ratio.** Real venues see far more cancels than fills; a mix with few
  cancels underweights the operation your id index exists to make fast.
- **Cancel position.** Cancelling the front of a queue, the middle, or the only
  order at a level are three different code paths, including level removal.
- **Sweep depth.** How many makers a crossing order consumes — this is v1 §9.3's
  K, and it's the variable that separates "matching is fast" from "matching is
  fast for trivial matches."
- **Order-type mix** (v2) — IOC, FOK and market orders never rest, so they
  shift the balance between insertion and matching; unfillable FOKs exercise the
  scan without the match.

Spec §10 requires a fixed seed and a documented mix precisely so that a v3
number is comparable to the v2 baseline. A change in the flow invalidates the
comparison as surely as a change in the machine.

**Report several scenarios rather than one blended number.** "Submit latency"
averaged over a mix hides more than it shows; separate figures for
*non-crossing submit*, *crossing submit at depth K*, *cancel*, and *replace* are
what let you attribute a v3 improvement to the structure you changed.

## 10. What to expect, and what to look for

Rough orders of magnitude on a modern desktop CPU, for calibration:

| | |
|---|---|
| L1 cache hit | ~1ns |
| L2 hit | ~4ns |
| Last-level cache hit | ~15–20ns |
| **Main memory (cache miss)** | **~80–100ns** |
| `malloc`/`free`, fast path | ~20–50ns |
| `malloc`, slow path / new page | hundreds of ns to µs |
| Timestamp read | ~20–30ns |

Now predict, before you measure — this is the useful exercise. In
[`price_level.hpp`](../../src/book/price_level.hpp) each resting order is a
separate `std::list` node, so sweeping K orders costs roughly K allocations'
worth of scattered memory, i.e. potentially K cache misses at ~80ns each. Write
down what you think p50 and p99 will be for a K=10 sweep, then measure. **Being
wrong is the valuable outcome** — a mispredicted result means you've found a
real gap in your model of the machine, which is exactly what v3 is for.

Things worth looking for in the baseline:

- **p99.9 ≫ p99** suggests rare expensive events — allocator slow paths, page
  faults — rather than uniformly slow code.
- **max orders of magnitude above p99.9** is usually the OS (a scheduler
  preemption), not your code. Worth confirming rather than optimizing.
- **p50 rising as the book deepens** points at something scaling with book size —
  which under v1 §9.3 would be a *complexity* bug, not a constant-factor one.

## 11. Checklist

Before you trust a number:

- [ ] Optimized build, sanitizers off, configuration recorded alongside the result
- [ ] Result consumed so the optimizer can't delete the work
- [ ] Magnitude is physically plausible (compare against §10's table)
- [ ] Warmup discarded; book warmed to a stated depth
- [ ] Percentiles reported, not a mean
- [ ] Measured against an intended schedule (response time), and labelled as such
- [ ] Sample vector preallocated; nothing but the operation inside the timed region
- [ ] Repeated runs; noise floor established from an unchanged binary
- [ ] Fixed seed; operation mix documented
- [ ] Machine, OS, compiler version and flags recorded with the numbers

## Further reading

- Gil Tene, *"How NOT to Measure Latency"* — the definitive talk on coordinated
  omission. Worth watching in full before building the harness.
- Google Benchmark's documentation, particularly on `DoNotOptimize` and why it
  exists.
- Brendan Gregg, *Systems Performance* — chapters on latency distributions and
  methodology (USE method), if you want the general systems framing.
