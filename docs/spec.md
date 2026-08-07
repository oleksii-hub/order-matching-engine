# Order Matching Engine — Product Specification (v1)

**Status:** authoritative for v1 · **Audience:** the implementing engineer

This is a product specification, not an implementation guide. It defines *what*
the v1 matching engine must do — its behavior, interface contracts, invariants,
and acceptance criteria — using standard limit-order-book terminology. It does
**not** dictate internal data structures, class design, or language mechanics;
those are the engineer's decisions, as long as the observable contract and
invariants below hold. Keywords **MUST**, **SHOULD**, **MAY** are used in the
usual RFC-2119 sense.

---

## 1. Purpose and scope

Build a **single-instrument central limit order book (CLOB)** that accepts limit
orders, matches them by **price-time priority**, and reports the resulting
trades. This is the core matching mechanism only — the piece every exchange and
trading venue is built around.

It is a learning project (modern C++, systems-level design) and a portfolio
artifact, so correctness, clean separation of concerns, and a thorough test
suite matter as much as the feature set.

**In scope for v1:** a single instrument; **limit orders** only, resting until
filled or cancelled (i.e. good-till-cancel semantics); order submission with
matching; order cancellation; trade reporting.

**Out of scope for v1:** see §10.

---

## 2. Domain model and terminology

- **Instrument** — the single traded symbol. Not modeled explicitly in v1; the
  whole engine *is* one instrument's book.
- **Side** — an order is either a **Buy** or a **Sell**. (Buy/Sell name the
  *action*. The resting collections are conventionally the **bids** (buy side)
  and **asks** (sell side); use bid/ask for book structure, buy/sell for an
  order's action.)
- **Limit order** — an instruction to buy (or sell) *up to* a given quantity at
  a price **no worse than** a stated limit: a Buy limit will trade at its limit
  price or lower, a Sell limit at its limit price or higher.
- **Order book** — the two-sided collection of unfilled resting orders. The
  **best bid** is the highest buy price; the **best ask** is the lowest sell
  price. The **spread** is the gap between them.
- **Price-time priority** — the matching rule: better price first; among orders
  at the same price, earlier arrival first (**FIFO**).
- **Aggressor / taker** — an incoming order that removes liquidity by matching
  against resting orders. **Maker** — a resting order that provided the
  liquidity. Every trade has exactly one maker order and one taker order.
- **Trade (execution / fill)** — the event produced when a taker matches a
  maker: an agreed quantity changing hands at an agreed price.
- **Partial fill** — a trade for less than an order's full quantity; the order
  retains its remainder.
- **Live order** — an order the engine currently holds: it has been accepted,
  rests in the book, and has remaining quantity ≥ 1. An order becomes live at
  the moment a remainder rests; it stops being live when it is fully filled or
  cancelled. An incoming order that fully fills on entry is **never** live.
  Only a live order can be cancelled, and only live orders can be matched
  against. This definition is load-bearing for §3.2, §4.2 and §7.

---

## 3. Data contracts

These are interface contracts (what crosses the engine's boundary). Internal
representation is the engineer's choice, subject to the constraints noted.

### 3.1 Order submission input

A submission MUST carry:

| Field      | Meaning                                                        |
|------------|----------------------------------------------------------------|
| order id   | Client-supplied identifier. Uniqueness rule in §3.2.            |
| side       | Buy or Sell.                                                    |
| price      | Limit price.                                                    |
| quantity   | Order size to buy/sell.                                         |

Representation constraints:

- **Price MUST be an integer** in the instrument's minor unit (ticks / cents /
  satoshi — whatever the smallest increment is). **Floating-point prices are
  forbidden** — they reintroduce rounding error into matching and settlement.
- **Quantity MUST be an integer** count.
- Both price and quantity MUST be **strictly positive** for a valid order (see
  §7 for rejection of invalid input).
- Both price and quantity MUST be **bounded above** (§3.3). Unbounded integers
  are not acceptable: the engine sums quantities, and §7.1/§9.1 forbid
  undefined behavior on any caller input.
- How ids are represented is the engineer's choice.

v1 assumes a positive-price instrument. Real markets do admit negative prices
(oil futures, calendar spreads), so this is a simplifying assumption about the
instrument, not a universal property of limit orders.

### 3.2 Order id uniqueness

**An order id MUST be unique for the life of the engine instance.** A submission
naming an id the engine has already accepted MUST be rejected as a duplicate
(§7), **whether or not that order is still live**. An id is never released: an
order that fills or is cancelled leaves the book, but its id stays spent.

A *rejected* submission does not spend its id. The id is claimed only once the
request has passed validation and is about to be matched, so a caller may retry
a corrected request under the same id.

Scoping uniqueness to *live* orders would be cheaper, and is rejected for two
reasons. It makes `cancel` ambiguous: once an id can be reused, a client
cancelling an id in the belief that it names one order can silently remove a
later order that inherited it. And it fails the moment anything accumulates
trades — a trade log, persistence, a market-data feed, drop-copy reconciliation
(all §10) — because two orders sharing an id over time cannot be told apart
after the fact. Real venues scope client order id uniqueness to a session or
trading day for exactly these reasons.

The cost is a set of accepted ids that grows for the life of the engine and is
never pruned. That is accepted for v1: this is an in-process library with no
session concept, so there is no moment at which pruning would be correct.
**Upgrade trigger:** the session boundary of §10, which is what would let ids be
reclaimed at rollover rather than retained forever.

The book's live-order index holds iterators into its price levels, so copying it
would leave those iterators pointing into the original. An order book (and any
engine owning one) MUST therefore be **non-copyable**; it MAY be movable, since
moving node-based containers keeps iterators valid.

### 3.3 Range limits

The engine MUST define, and document as part of its contract, two constants:

| Constant      | Meaning                              |
|---------------|--------------------------------------|
| `MaxPrice`    | Largest accepted limit price.        |
| `MaxQuantity` | Largest accepted order quantity.     |

Both MUST be **real bounds, not the maximum of their representation type**. A
limit equal to the type maximum cannot be exceeded by any value the caller can
express, which makes the matching rejection reason of §7.2 unreachable and its
acceptance test in §11 impossible to write.

The rule to satisfy: **`MaxPrice × MaxQuantity` MUST fit in the engine's integer
type.** That product is an order's notional value — the first quantity a fee,
risk or margin calculation needs. v1 computes no notional and performs no
aggregation, so this is not a bound v1's own arithmetic requires; it is chosen
now so that adding one later cannot overflow and cannot force the published
limits to be renegotiated with callers.

A concrete instantiation that satisfies this, and which the engine MAY adopt:
64-bit price and quantity with `MaxQuantity = 2^32 − 1` and `MaxPrice = 2^31 −
1`. Their product is 9 223 372 030 412 324 865, inside the signed 64-bit range.

Separately, an engine that *does* aggregate quantities — level totals, per-order
cumulative fills, any running volume — MUST also bound the number of live orders
it accepts, so that `MaxQuantity × (maximum live orders)` is a real bound rather
than an assumption about how large the book ever gets.

Submissions exceeding either limit are rejected (§7), not clamped, and not
undefined.

### 3.4 Trade output

Each trade the engine reports MUST identify:

| Field           | Meaning                                                  |
|-----------------|----------------------------------------------------------|
| maker order id  | The resting order that was matched.                      |
| taker order id  | The incoming aggressor order.                            |
| price           | The execution price (see §5 — always the maker's price). |
| quantity        | The matched quantity.                                    |

A trade **SHOULD** also carry the **aggressor side** (whether the taker was a
Buy or a Sell). It costs nothing to populate and it is what makes the trade
stream usable as market data — signing a trade as buyer- or seller-initiated is
impossible to recover afterwards without it.

A trade MAY additionally carry its own trade id or a sequence number if the
engineer finds them useful; neither is required by v1.

---

## 4. Operations

The engine MUST expose at least these two operations. Signatures shown are
conceptual — adapt naming/shape to your language idiom.

### 4.1 Submit order

`submit(order) -> accepted { trades, outcome, resting quantity } | rejected { reason }`

1. Validate the request (§7). On failure, reject it and leave the book
   unchanged.
2. Otherwise run the matching algorithm (§5).
3. Report every trade produced, in the order they occurred.
4. Any unfilled remainder rests in the book on its own side, at its price, at
   the back of that price level's FIFO queue.

An order that crosses the book on entry MAY produce zero, one, or many trades
(walking multiple resting orders and/or price levels) before any remainder
rests.

**Result shape.** "Resting outcome" MUST be explicit, not something the caller
infers by summing trade quantities. An accepted submission MUST report which of
these happened, together with the quantity left resting:

| Outcome              | Trades | Resting qty | Order is live? |
|----------------------|--------|-------------|----------------|
| rested               | none   | = original  | yes            |
| partially filled     | ≥ 1    | ≥ 1         | yes            |
| fully filled         | ≥ 1    | 0           | no             |

A taker with **zero remainder MUST NOT be inserted into the book** — not even
transiently. A fully filled taker never becomes live, and so can never be
cancelled and never appears in any inspection (§6).

### 4.2 Cancel order

`cancel(order id) -> cancelled { cancelled quantity } | rejected { reason }`

- Removes the identified live order from the book entirely.
- On success MUST report the **remaining quantity that was removed**. This is
  what makes invariant §8.5 (conservation) observable at the API boundary —
  without it, "executed + cancelled = original" cannot be checked by a caller
  or a test.
- MUST reject if the id refers to no live order — i.e. it was never submitted,
  already fully filled, or already cancelled. (Note this is distinct from the
  duplicate-id rule of §3.2: a cancelled or filled id is *not live*, so cancel
  rejects it as unknown, while a *submit* of that same id is rejected as a
  duplicate. Both rejections are correct and they are not in tension.)
- Cancelling MUST NOT disturb the queue position of any other order.

---

## 5. Matching algorithm

An incoming order is the **taker**. It matches **only against the opposite
side** — a Buy against the asks, a Sell against the bids — and **never against
its own side**.

**Cross condition** (does the taker trade against the best opposite order?):

```
incoming Buy  crosses if  incoming.price >= best ask price
incoming Sell crosses if  incoming.price <= best bid price
```

**Loop:**

1. Look at the best resting order on the opposite side (best price; within that
   price, the FIFO-front order).
2. If there is none, or the prices no longer cross → **stop**.
3. Trade `min(taker remaining qty, maker remaining qty)`.
   - **Execution price = the maker (resting) order's price.** Any price
     improvement accrues to the taker. This is standard CLOB behavior and the
     reason maker price — not taker price — is used.
4. Decrease both orders' remaining quantity by the traded amount, and report the
   trade.
   - If the maker order is now fully filled → remove it from the book.
   - If it is partially filled → it stays where it is; **only its remaining
     quantity changes, its queue position is unchanged** (partial fills MUST
     preserve time priority — an order must not lose its place because it
     matched a smaller counter-order).
5. If the taker still has quantity, repeat from 1.
6. When no further match is possible, any taker remainder rests (§4.1).

**Price-time priority MUST hold throughout:** a better-priced resting order
always matches before a worse-priced one regardless of arrival time; only among
equal prices does earlier arrival win.

---

## 6. Book maintenance rules

- A price level that becomes empty MUST be removed from the book, not retained
  as an empty entry. "Best bid / best ask" therefore refer to real resting
  liquidity, never to a stale empty level.
- The engine SHOULD provide read-only inspection sufficient to test and observe
  state — at minimum best bid price, best ask price, the FIFO contents of a
  given price level, and the remaining quantity of a live order by id.
- Best bid and best ask MUST be representable as **absent** when that side is
  empty — an empty optional, not a sentinel price, which would compare as a real
  price and silently participate in the cross condition of §5.
- That inspection surface is **additive**: it exists for tests and diagnostics,
  and deleting it MUST NOT change any matching behavior. Matching of course
  *uses* the best bid and best ask (§5) — it is defined in terms of them — but
  it MUST reach them through the book's own internals, not by routing the hot
  path through the public diagnostic accessors. The test suite is a consumer of
  the book, not a reason to widen its interface into the matching path.

---

## 7. Validation and error handling

### 7.1 Error model

**This engine does not use exceptions.** No engine operation throws; no engine
operation catches. The code MUST be correct and complete under that model — not
merely "happens to not throw today". Everything below follows from it.

The engine distinguishes **untrusted boundary input** from **internal
invariants**, and MUST handle them by different mechanisms:

- **Boundary input** — a caller's submit/cancel request — is validated and, on
  failure, **rejected via an explicit, inspectable value returned from the
  call**. Invalid input MUST NOT abort the process and MUST NOT trigger
  undefined behavior. The set of rejection reasons is part of the contract
  (§7.2). A rejection is a normal, expected outcome, not an error condition.
- **Internal invariants** — facts that hold only if the engine's own code is
  correct, e.g. never reducing a resting quantity below zero, never leaving an
  empty level in the book — are **not** rejection values and MUST NOT be
  reported to the caller. They are enforced with **assertions**. A violated
  invariant is a bug in the engine, and failing fast at the point of violation
  is the desired behavior.
- **Allocation failure is fatal, not a rejection.** With exceptions unavailable,
  an out-of-memory condition terminates the process; the engine does not attempt
  to recover from it and callers MUST NOT expect a rejection reason for it. For
  an in-process v1 library this is a deliberate, stated simplification rather
  than an oversight.

**Consequences of the no-exception model that the engine MUST honor:**

- Every operation is **all-or-nothing by construction**. There is no partially
  applied failure to unwind: a rejected request touches nothing, and an accepted
  request runs to completion. §7.1 is therefore the reason the spec needs no
  separate exception-safety guarantee — but the engine MUST NOT introduce a
  failure mode mid-match that would require one.
- A returned rejection MUST be **impossible to ignore silently**. Since there is
  no exception to force the issue, the result type carries that burden: it
  SHOULD be marked so that discarding it is diagnosed at compile time.

**Assertion policy.** The assertion mechanism is the engineer's choice, but the
policy MUST be deliberate and stated:

- Assertions MUST be **active in the test and sanitizer builds**, and the whole
  acceptance suite (§11) MUST be exercised in a build where they are live.
  Invariants that are compiled out during testing are decoration.
- Whether assertions survive into a release build is the engineer's call; make
  it a decision, not an accident of the default flags.
- An assertion condition MUST be free of side effects, so that compiling it out
  cannot change behavior.
- Assertions guard *engine* logic only. An assertion MUST NEVER be the thing
  that validates caller input — that would turn hostile input into a process
  abort, contradicting §7.1.

### 7.2 Rejection reasons

The engine MUST define and enforce at least:

| Reason                 | Condition                                                        |
|------------------------|------------------------------------------------------------------|
| duplicate order id     | Submitted id was already accepted by this engine instance (§3.2), whether or not that order is still live. |
| invalid quantity       | Submitted quantity is not strictly positive.                     |
| quantity out of range  | Submitted quantity exceeds `MaxQuantity` (§3.3).                 |
| invalid price          | Submitted price is not strictly positive.                        |
| price out of range     | Submitted price exceeds `MaxPrice` (§3.3).                       |
| unknown order (cancel) | Cancel targets an id that is not live — never submitted, already fully filled, or already cancelled. |

The two quantity reasons MAY be merged into one, and likewise the two price
reasons, provided the surviving reason still names the offending field. What is
not acceptable is a single undifferentiated "bad input" reason: the caller must
be able to tell *which* field it got wrong.

When a request violates more than one rule, the engine MUST return the **first
applicable reason in the table order above**. Duplicate id deliberately
outranks the field checks: a spent id is a protocol-level fault whatever the
rest of the request carries, which is also how real venues treat a reused
client order id. Note the tension this could create with §3.2 and how it is
resolved: *detecting* a duplicate must not itself claim anything, because the
id is spent only when a request is accepted — checking precedes claiming, so a
caller whose fresh-id request was rejected on a field may still retry a
corrected request under the same id. Beyond that, the specific order matters
less than having one: §11's reference model is compared against the engine
rejection-for-rejection, and an unspecified order makes that comparison fail on
differences that are not bugs.

### 7.3 Validation by construction

Making a field's type unable to represent an invalid value is a legitimate way
to satisfy a rule here — but it **relocates the boundary check, it does not
remove it**. If price becomes a type that cannot hold a non-positive value, then
constructing that type *is* the trust boundary, and:

- its fallible construction MUST return the rejection reason from §7.2 rather
  than asserting, aborting, or having a precondition the caller can violate —
  an asserting constructor reachable from raw caller input is a process abort on
  bad input, which §7.1 forbids;
- there MUST be exactly one entry point where a raw caller-supplied integer is
  converted into the validated type, and that is where the reason is produced;
- once past that point, the invalid case is genuinely unreachable, and a further
  runtime check for it is dead code that MUST NOT be kept — a dead check invites
  a reader to believe the value is still untrusted.

Enforce each rule exactly once, in one place.

---

## 8. Invariants (post-conditions after every operation)

After the engine finishes processing any submit or cancel, all of these MUST
hold:

1. **The book is never crossed:** best bid price < best ask price whenever both
   sides are non-empty. (A cross can't persist — it would have matched.)
2. **No non-positive resting quantities:** every resting order has quantity ≥ 1.
3. **No empty price levels** are retained.
4. **FIFO integrity:** within a price level, resting orders remain in arrival
   order; matching consumes from the front, new rest joins the back, partial
   fills don't reorder.
5. **Conservation:** for each *accepted submission* — a rejected one moves no
   quantity at all — executed quantity + remaining (or cancelled) quantity
   equals its original quantity; no quantity is created or lost. Since §3.2
   spends an id permanently, each accepted submission has exactly one id and the
   two ways of counting agree. This MUST be checkable
   from outside the engine: the executed quantity
   comes from the reported trades, the resting remainder from the submit result
   (§4.1) or inspection (§6), and the cancelled quantity from the cancel result
   (§4.2).
6. **Determinism:** the same sequence of operations always produces the same
   trades and the same resulting book (see §9.6 for what this forbids).

Each invariant above is either enforced by an assertion inside the engine
(§7.1), covered by tests (§11), or both. An invariant with neither is not a
requirement, it is a wish — every item on this list MUST have at least one of
the two.

---

## 9. Technical constraints and non-functional requirements

Functional correctness is §5–§8. This section is the rest of the contract: the
properties a reviewer would check that no functional test can catch.

### 9.1 Language and build

- Implemented in **modern C++** (C++20 or later).
- **No floating-point** for price, quantity, or any monetary value.
- **No exceptions** (§7.1). The engine neither throws nor catches, and its
  correctness MUST NOT depend on stack unwinding — no operation may need a
  rollback that only an exception could perform. A compile-only build with
  exceptions disabled MUST verify this. Note that disabling them does not stop
  the standard containers throwing; it turns an allocation failure into
  termination, which is what §7.1 already specifies. The library MUST NOT
  impose that flag on consumers, who may build either way.
- Compiles **warning-clean at a high warning level**, with warnings treated as
  errors in the project's own build.
- MUST run clean under **AddressSanitizer** and **UndefinedBehaviorSanitizer**,
  with the full acceptance suite (§11) executed under both, and with assertions
  live (§7.1).

### 9.2 Concurrency

**v1 is single-threaded.** No concurrency is required; do not add it. The engine
is explicitly **not** internally synchronized and MUST NOT pay for locking it
does not need. Serializing calls is the caller's responsibility, and that is a
documented property of the interface rather than an omission.

### 9.3 Complexity requirements

Complexity is part of the observable contract. The spec does not dictate data
structures, but it does bound cost — a correct engine that scans the book on
every cancel is not an acceptable v1.

Let **N** = live orders in the book, **P** = distinct occupied price levels on a
side, **K** = resting orders actually consumed by a given match.

| Operation                                | Required bound        |
|------------------------------------------|-----------------------|
| best bid / best ask lookup               | O(1)                  |
| locate the price level for a given price | O(1) or O(log P)      |
| submit that does not cross (rests only)  | O(1) or O(log P)      |
| append a resting order to a level        | O(1)                  |
| submit that crosses                      | O(K) + level lookup   |
| remove a fully filled maker from a level | O(1)                  |
| remove an emptied price level            | O(1) or O(log P)      |
| **cancel by order id**                   | **O(1) or O(log P)**  |

**No operation may be O(N) in the number of live orders.** Two of these carry
the real design weight:

- **Cancel** is the one that bites. Reaching a resting order from its id without
  walking the book requires an index from order id to the order's location, and
  keeping that index correct across insertion, partial fill, full fill, cancel,
  and level removal is the hard part of v1. A book-walking cancel passes every
  functional test in §11 and is still a failure against this spec.
- **A crossing submit** must cost in proportion to the liquidity it actually
  consumes — never in proportion to total book depth. Walking untouched orders
  or untouched levels to find the ones to match is a violation.

Constant-factor and latency work — cache layout, branch behavior, benchmarking —
is **not** required by v1 (§10). These bounds are about algorithmic shape only.

### 9.4 Memory and ownership

- The engine MUST NOT leak or corrupt memory.
- Each resting order MUST have a **single, unambiguous owner**. Reference-counted
  shared ownership of book entries is not appropriate for a matching book and
  SHOULD be avoided; if the design needs an object reachable from two places
  (the level's queue and the id index of §9.3), one of them owns and the other
  refers.
- Any handle, reference, iterator, or index the engine retains into the book
  MUST remain **valid or be updated in lockstep** across every mutation: append,
  partial fill, full fill, cancel, and price-level removal. Invalidation here is
  the most likely source of undefined behavior in this project, which is why §9.1
  requires the suite to run under the sanitizers.
- Steady-state allocation-free matching (pools, arenas, no per-trade allocation)
  is **out of scope for v1** — deferred deliberately (§10), not required.

### 9.5 Separation of concerns

The order book's *state* (levels, ordering, level cleanup) MUST be testable
independently of the *matching logic*, and the matching logic MUST be testable
against a known book state. A different matching policy should be replaceable
without rewriting the book. This is a structural requirement; the exact module
boundaries are the engineer's.

### 9.6 Determinism

Invariant §8.6 requires that the same sequence of operations always produce the
same trades and the same resulting book. Concretely, the engine MUST NOT let
observable output depend on:

- wall-clock time or any real-time source (FIFO ordering needs none — §10);
- randomness of any kind;
- pointer or address values, including ordering or hashing derived from them;
- iteration order of an unordered container, where that order can reach the
  output — this is the easiest one to introduce by accident and the hardest to
  notice, since it is stable within a run and varies across builds;
- uninitialized memory, or any other unspecified or implementation-defined
  behavior.

Determinism MUST be verified, not assumed (§11).

---

## 10. Explicitly out of scope for v1

Deferred to v2+ (each a reasonable future increment):

**Order handling**

- Order types beyond resting limit orders: **market**, **IOC/FOK**, **GTD**,
  **stop / stop-limit**, iceberg/hidden.
- **Cancel/replace (amend)** of a live order, and the priority rules that go
  with it (which amendments keep queue position and which lose it).
- **Self-trade prevention.** Note this is not merely deferred: v1 carries no
  account or participant identity on an order, so STP is not even *expressible*
  in the v1 data contract. Adding it starts with adding that field.

**Exchange rules v1 does not model**

- **Tick-size and lot-size validation** — rejecting prices off the tick grid or
  quantities that are not a multiple of the lot size. v1 range-checks price and
  quantity (§3.3) and nothing more.
- **Price bands / limit-up-limit-down**, and maximum order value checks.
- **Session state machine**: pre-open, opening and closing auctions, continuous
  trading, halts, close. v1 is continuous trading, always open.
- **Risk / margin / position limits**, fees, settlement.

**Systems concerns**

- **Multiple instruments** / a book registry.
- **Persistence & recovery**, journaling, snapshots. Also the session boundary
  that would let order ids be reclaimed rather than retained for the life of the
  engine instance (§3.2).
- **Networking / FIX** or any wire protocol; the engine is an in-process library.
  With it would come the separation of a client-supplied order id from an
  engine-assigned one (FIX `ClOrdID` vs `OrderID`); v1 has only the client's.
- A **market-data feed** beyond the trades returned from `submit`: depth
  snapshots, incremental book updates, aggregated level quantities.
- **Wall-clock timestamps** and any real-time clock dependency (FIFO ordering
  needs none — and §9.6 forbids it).
- **Thread safety and concurrency** of any kind (§9.2).
- **Latency and throughput engineering**: benchmarks, allocation-free steady
  state, cache-conscious layout. v1 fixes algorithmic complexity (§9.3) and
  stops there.

---

## 11. Acceptance criteria

v1 is done when the following are implemented and covered by automated tests
(organized one file per behavior domain), passing clean under the sanitizers of
§9.1 with assertions live:

**Matching:**
- No-match: a non-crossing order rests; no trade produced.
- Full fill: taker fully filled by one maker.
- Partial fill — taker side: taker larger than maker; maker fully filled, taker
  remainder rests.
- Partial fill — maker side: maker larger than taker; taker fully filled, maker
  remainder stays with unchanged queue position.
- Multi-order / multi-level walk: one taker sweeps several makers and price
  levels in correct price-then-time order.
- Boundary: equal prices **do** cross and trade.
- Price-time priority: at one price, earlier arrivals fill first; a better price
  fills before a worse one regardless of arrival time.
- Execution price is always the maker's price (verify price improvement goes to
  the taker).
- A fully filled taker does not rest: it is absent from the book and from
  inspection, and cancelling it is rejected (§4.1).
- Submit results report the correct outcome and resting quantity for each of the
  three cases in the §4.1 table.

**Book maintenance:**
- Exhausting a price level removes it, and best bid / best ask move to the next
  occupied level.
- A taker that clears one level but does not cross the next stops there: its
  remainder rests and the spread widens accordingly.
- Operations against a completely empty book, and against a book with only one
  side populated, behave correctly.

**Cancel:**
- Cancel a resting order removes it; it no longer matches or appears in the book.
- Cancel preserves other orders' queue positions.
- Cancelling the front-of-queue order promotes the next order to the front.
- Cancelling the last order at a level removes the level.
- Cancel of an unknown / already-filled / already-cancelled id is rejected;
  cancelling the same id twice is rejected the second time.
- Cancel reports the removed remaining quantity, including for an order that was
  already partially filled.

**Validation:**
- Non-positive quantity rejected; non-positive price rejected (or unrepresentable
  by construction, per §7.3).
- Quantity above `MaxQuantity` and price above `MaxPrice` rejected (§3.3).
- Duplicate id rejected, in all three cases: while the original is still live,
  after it was fully filled, and after it was cancelled (§3.2).
- Precedence: resubmitting a spent id with malformed fields reports the
  duplicate, not the field (§7.2).
- Every rejection leaves the book bit-for-bit unchanged.

**Invariants (§8):** covered by assertions and/or tests across the scenarios
above — in particular, the book is never left crossed and quantity is conserved.

**Property-based / model-based testing.** Example-based tests confirm the cases
the engineer thought of; the invariants of §8 are universally quantified and
deserve a test that is too. v1 MUST include a randomized test that:

- generates long pseudo-random sequences of submits and cancels (from a **fixed,
  recorded seed**, so a failure is reproducible), deliberately biased to produce
  crossing orders, repeated prices, and cancels of live ids;
- runs each sequence against both the engine and a deliberately naive reference
  model — an obviously correct implementation optimized for readability, not
  speed, e.g. a flat list scanned linearly;
- asserts the two produce **identical trade sequences** and identical resulting
  book state;
- re-checks **all six invariants of §8 after every single operation**, not only
  at the end of the run, so a violation is caught at the operation that caused it.

This is the test that finds the bugs a hand-written suite misses, and the
reference model is cheap precisely because §9.3's complexity bounds do not apply
to it.

**Determinism (§8.6, §9.6):** a test that replays an identical operation
sequence twice — in the same process and in a freshly constructed engine — and
asserts byte-identical trades and book state.
