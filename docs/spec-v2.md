# Order Matching Engine — Product Specification (v2)

**Status:** authoritative for v2 · **Amends:** [`spec.md`](spec.md) (v1) ·
**Audience:** the implementing engineer

This document is a **delta**. Everything in the v1 specification remains in
force except where a section below explicitly amends or replaces it. Read the
two together; where they disagree, v2 wins.

Like v1, this is a product specification and **not an implementation guide**. It
defines *what* the engine must do — behavior, interface contracts, invariants,
complexity bounds and acceptance criteria. It does **not** dictate internal data
structures, class design, or language mechanics; those remain the engineer's
decisions, as long as the observable contract and the invariants hold. Keywords
**MUST**, **SHOULD**, **MAY** are used in the usual RFC-2119 sense.

**Notation.** A reference like "§4.1 (v1)" points into [`spec.md`](spec.md); a
bare "§4.1" points into this document.

---

## 1. Scope of v2

v2 has two themes: **completing the order lifecycle for continuous trading**,
and **learning to measure the engine**.

**In scope:**

- **Time in force** — good-till-cancel (v1's behavior), immediate-or-cancel,
  fill-or-kill.
- **Market orders** — a taker with no limit price.
- **Cancel/replace (amend)** of a live order, with explicit queue-priority rules.
- **A performance measurement harness** and a recorded latency baseline (§10).

**Out of scope for v2:** see §11. Three deferrals deserve naming up front
because they are the most tempting to violate:

- **v2 does not optimize anything.** §10 requires the engine to be *measured*,
  not made faster. Replacing a data structure because the harness made it look
  slow is v3 work, and doing it inside v2 destroys the baseline that v3 is
  measured against. Record the number; do not chase it.
- **v2 remains single-threaded** (§9.2 v1). The harness measures one thread.
- **v2 has no participant identity and no self-trade prevention.** Both are
  deferred to v5 (§11). An order still carries no notion of who sent it, so a
  trade between two orders from the same entity is, as in v1, an ordinary trade.

---

## 2. Domain additions

Added to the v1 terminology of §2 (v1):

- **Time in force (TIF)** — how long an order remains eligible to trade:
  - **GTC** (good-till-cancel) — v1's only behavior: any remainder rests until
    filled or cancelled.
  - **IOC** (immediate-or-cancel) — trade whatever can trade now; any remainder
    is killed rather than rested.
  - **FOK** (fill-or-kill) — trade the *entire* quantity immediately or trade
    nothing at all.
- **Market order** — a taker with no limit price, willing to trade at any price
  available. Contrast with a **limit order**, which carries one (§2 v1).
- **Killed quantity** — quantity that leaves an accepted order without either
  executing or resting, because its time in force forbade it from resting.
  Distinct from **cancelled quantity**, which is withdrawn by a later explicit
  `cancel` (§4.2 v1) or `replace` (§4.5). Both are terminal; they are separated
  because they answer different questions about the order's life. (In FIX
  terms, killed corresponds to *Expired*, cancelled to *Canceled*.)
- **Amend / replace** — modifying a live order's price or quantity in place of
  cancelling it and submitting a new one.
- **Leaves quantity** — for a replace, the quantity the replacement order is
  created with: its new total quantity minus the quantity the original had
  already executed (§4.5). FIX calls the corresponding field `LeavesQty`.
- **Fillable quantity** — for a given taker, the total quantity that *would*
  execute if it were matched right now. Needed by FOK (§4.4), and computed
  without mutating the book.

---

## 3. Data contract amendments

### 3.1 Order submission input — amends §3.1 (v1)

A submission MUST carry, in addition to the v1 fields:

| Field          | Meaning                                                     |
|----------------|-------------------------------------------------------------|
| order type     | Limit or Market.                                             |
| time in force  | GTC, IOC or FOK.                                             |

And **price becomes conditional**:

- A **limit** order MUST carry a price, subject to every v1 constraint
  (integer, strictly positive, ≤ `MaxPrice`).
- A **market** order MUST NOT carry one. A market order with a price, or a limit
  order without one, is a malformed request and MUST be rejected (§7).

Whether this is expressed as an optional price, as two request types, or some
other way is the engineer's choice — but the rule of §7.3 (v1) applies with full
force: if the type system is used to make the invalid combination
unrepresentable, then constructing that type *is* the trust boundary, it MUST
produce the rejection reason rather than assert, and there MUST be exactly one
place where a raw caller request is converted.

A submission that omits time in force MAY be treated as GTC by the *caller-facing
default*, so that v1 call sites keep compiling and keep meaning what they meant.
That is a convenience of the interface, not a relaxation of the contract: the
engine's internal representation MUST always carry an explicit TIF.

### 3.2 Order id, and the id an amend uses — amends §3.2 (v1)

v1's rule is unchanged: an order id is unique for the life of the engine
instance, spent on acceptance, and never released.

v2 adds the amend case, and the rule **follows from** v1 rather than modifying
it. A replace MUST carry **a new, unused order id** and name the original id
separately. It cannot reuse the original id, because the original id was spent
the moment the original order was accepted. The replacement claims the new id on
acceptance; the original id remains spent forever and never again names a live
order.

This is also how real venues behave — FIX carries a fresh `ClOrdID` alongside
`OrigClOrdID` on a cancel/replace — so v1's uniqueness rule turns out to have
bought the correct amend semantics for free.

After a successful replace, `cancel` of the **original** id MUST be rejected as
unknown (it is not live), and `cancel` of the **new** id MUST succeed while the
replacement is live. Both follow directly from §4.2 (v1).

### 3.3 Range limits and the live-order bound — amends §3.3 (v1)

`MaxPrice` and `MaxQuantity` are unchanged.

v1 §3.3 contains a conditional clause that v2 **triggers**:

> an engine that *does* aggregate quantities — level totals, per-order
> cumulative fills, any running volume — MUST also bound the number of live
> orders it accepts.

FOK's fillable-quantity computation (§4.4) sums maker quantities across the
book. That is an aggregation over an unbounded number of live orders, so the
clause fires and its obligation is now mandatory:

- The engine MUST define and document a third constant, **`MaxLiveOrders`**.
- `MaxQuantity × MaxLiveOrders` MUST fit in the engine's integer type, so that
  a fillable-quantity sum cannot overflow for any book the engine will accept.
- Like the other two, `MaxLiveOrders` MUST be a **real bound**, not the maximum
  of a type, so that the rejection of §7.1 is reachable and testable.
- A submission that would cause the number of live orders to exceed
  `MaxLiveOrders` MUST be **rejected** (§7), not clamped, and the book MUST be
  left unchanged. Note the ordering subtlety: an incoming order that would rest
  is checked against the bound; a taker that fully fills adds no live order and
  MUST NOT be rejected by this rule even when the book is at the limit.

**The check is decidable before matching**, which is what lets it obey "checking
precedes claiming" (§7.2 v1) without a rollback. A taker that produces at least
one trade and still has a remainder must have fully consumed every maker it
traded against — had any maker survived, the taker's last trade would have
exhausted the taker instead. So it removed at least one live order before adding
its own, and cannot raise the count. A killed remainder (IOC, FOK, market) never
rests at all. The only submission that can increase the live count is therefore
a GTC limit order that **does not cross**, and whether it crosses is a
read-only comparison against the best opposite price.

**Replace is never rejected by this rule.** A priority-retaining replace keeps
one live order live; a priority-losing replace removes the original before the
replacement can rest (§4.5). Neither raises the count.

The alternative — capping the fillable scan rather than the book — is rejected
here: a scan that stops early cannot answer FOK's question correctly, and an
engine that silently kills a fillable FOK is wrong in a way no caller can see.

### 3.4 Trade output — unchanged from §3.4 (v1)

A trade still reports maker id, taker id, price, quantity and aggressor side.

Trades produced by a market order are, as always, priced at the maker's price
(§5 v1). A market order therefore has no price of its own anywhere in the
output, which is correct: it never had one.

---

## 4. Operations

### 4.1 Submit — amends §4.1 (v1)

The submit procedure of §4.1 (v1) is unchanged in outline: validate, match, report
trades in order, dispose of any remainder. What changes is **how a remainder is
disposed of** — v1 had one answer, v2 has two — and consequently the result.

**The outcome MUST be reported explicitly and MUST NOT be derivable by the
caller from the other fields.** v1 could get away with inferring it from "were
there trades" and "is anything resting". v2 cannot: an IOC that matched nothing
has no trades and nothing resting, which under v1's inference is
indistinguishable from a rested order, and is in fact its exact opposite. An
engine that computes its outcome from its other result fields is wrong under
this spec even if it happens to produce the right answer for the cases tested.

An accepted submission MUST report: the trades, the quantity left **resting**,
the quantity **killed**, the **outcome**, and — when killed quantity is non-zero
— the **kill reason**.

| Outcome              | Trades | Resting | Killed   | Live? | Arises from                        |
|----------------------|--------|---------|----------|-------|------------------------------------|
| Rested               | none   | = orig  | 0        | yes   | GTC limit that did not cross        |
| PartiallyFilled      | ≥ 1    | ≥ 1     | 0        | yes   | GTC limit, partial cross            |
| FullyFilled          | ≥ 1    | 0       | 0        | no    | any type, fully matched             |
| Killed               | ≥ 0    | 0       | ≥ 1      | no    | IOC/market remainder, unfillable FOK |

Kill reasons MUST distinguish at least:

| Kill reason           | Condition                                                   |
|-----------------------|-------------------------------------------------------------|
| time in force         | IOC (or market) remainder that may not rest.                |
| unfillable            | FOK, limit or market, whose fillable quantity was below its order quantity — including zero, against an empty opposite side. |

Two reasons are enough to make the field worth having now: a caller seeing
`Killed` with no trades needs to know whether its FOK was refused or its IOC
simply found nothing. v5's self-trade prevention adds a third (§11).

Rules that hold across all outcomes:

- **Killed quantity never enters the book**, not even transiently — the same
  requirement §4.1 (v1) makes of a fully filled taker, for the same reason.
- A killed order is **never live**: it cannot be cancelled, cannot be amended,
  and does not appear in inspection (§6).
- **Only a GTC limit order can rest.** Every other combination either fills or
  is killed.
- An accepted submission **spends its id** (§3.2 v1) regardless of outcome — a
  killed order was accepted, it merely did not survive. Resubmitting that id
  MUST be rejected as a duplicate.

### 4.2 Market orders (new)

A market order is a taker with no price. It is defined entirely by two changes:

- **It always crosses.** The cross condition of §5 (v1) does not apply to it;
  wherever the book has an opposite-side order, a market order matches it. It
  is never "too far away" to trade.
- **Its remainder is always killed**, never rested — it has no price at which
  it could rest.

Consequences the engine MUST honor:

- A market order against an **empty opposite side** produces **zero trades** and
  is `Killed` with killed quantity equal to its original quantity. The kill
  reason is *time in force* for a market IOC, and *unfillable* for a market FOK:
  a FOK is always decided by its fillable-quantity check (§4.4), and an empty
  side is simply the case where that quantity is zero. This is an **outcome, not
  a rejection**: the request was well-formed and was accepted, and the market
  simply had nothing to offer. It spends its id. (See §4.4 for why the same
  choice is made for FOK.)
- Execution price remains the **maker's** price at every step (§5 v1). A market
  order that sweeps several levels therefore trades at several different prices,
  which is exactly the risk a market order carries.
- A market order is subject to `MaxQuantity` but not to `MaxPrice`, having no
  price to check.

**TIF interaction.** A market order is inherently immediate:

| Combination      | Legal? |                                                        |
|------------------|--------|--------------------------------------------------------|
| Market + IOC     | yes    | The natural reading, and the default if TIF is omitted. |
| Market + FOK     | yes    | All-or-nothing at any price; a meaningful order.        |
| Market + GTC     | **no** | MUST be rejected (§7). A GTC order must be able to rest, and a market order can never rest; the combination has no possible behavior. |

### 4.3 Immediate-or-cancel (new)

An IOC order matches by the ordinary algorithm of §5, and then:

- Any remainder is killed, with kill reason *time in force*.
- The book is left exactly as ordinary matching left it. IOC changes only the
  disposal of the taker's remainder; it never affects makers.
- An IOC that crosses nothing produces zero trades and is `Killed` with killed
  quantity equal to its original quantity.

### 4.4 Fill-or-kill (new)

A FOK order MUST be all-or-nothing:

1. Compute the **fillable quantity** — the total that would execute if this
   order were matched against the current book, honoring price-time priority
   and the cross condition.
2. If fillable quantity **< order quantity**: produce **no trades**, leave the
   book **bit-for-bit unchanged**, and report `Killed` with kill reason
   *unfillable* and killed quantity equal to the order quantity.
3. Otherwise match normally. By construction the order fully fills, so the
   outcome is `FullyFilled` with zero resting and zero killed.

**The computation MUST NOT be implemented as "match, then roll back."** This is
not a performance preference; it follows from §7.1 (v1), which requires every
operation to be *all-or-nothing by construction* and forbids introducing a
failure mode mid-match that would need unwinding. A speculative match that
mutates the book and then reverses itself is precisely such a mode, and it also
risks violating conservation (§8.5) and determinism (§8.6) if the reversal is
imperfect. Determine the answer first; mutate only once committed.

**The scan and the match MUST agree.** Step 1 predicts what step 3 will do, so
any rule that can stop or skip a match during matching must be applied by the
scan as well. In v2 there is no such rule beyond the cross condition, which is
why the scan is a plain walk. v5's self-trade prevention introduces one, and
then the scan MUST apply it too (§11).

An unfillable FOK is an **outcome, not a rejection**, for the same reason as an
empty-book market order: rejections (§7) are for malformed requests and protocol
faults, and an unfillable FOK is a perfectly well-formed request that the market
could not satisfy. Keeping it an outcome also keeps conservation (§8.5) uniform
across every accepted submission. It spends its id.

### 4.5 Cancel/replace — amend (new operation)

`replace(original id, new request) -> replaced { cancelled qty, trades, resting qty, killed qty, outcome, priority retained } | rejected { reason }`

A replace MUST be **atomic**: it either takes full effect or leaves the book
bit-for-bit unchanged. There is no state in which the original has been removed
and the replacement has not been placed.

**Preconditions**, each with its own rejection reason (§7):

- The original id MUST name a **live** order. If it does not — never submitted,
  fully filled, cancelled, or already replaced — reject as unknown order, the
  same condition and reasoning as §4.2 (v1).
- The new order id MUST be **unused** (§3.2). A spent id is rejected as a
  duplicate.
- The replacement MUST NOT change **side**. A side change is a different order,
  not an amendment of this one; the caller MUST cancel and submit instead.
- The replacement MUST be a **GTC limit** order. IOC, FOK and market are
  immediate-execution instructions and cannot describe a resting order's new
  shape; a caller wanting immediate execution should cancel and submit.
- Quantity in a replace is the **new total order quantity**, not a new
  remainder — this is FIX's convention and the one the engine adopts. If the new
  total is **less than or equal to the quantity already executed** on the
  original order, the replacement is rejected with a dedicated reason. (The
  alternative — treating it as a cancel — is defensible and is what some venues
  do; it is rejected here because it makes one operation silently do the job of
  another, which is harder to test and harder to reason about.)

**Quantity accounting.** Let the original order have quantity `Q`, of which `E`
has executed, so `Q − E` remains. Let the replace request carry new total `T`
(where `T > E`, or it was rejected above). Every accepted replace, whichever row
of the priority table it falls into, is accounted as two orders:

- The **original** is closed: its whole remaining quantity `Q − E` is
  **cancelled**, and reported as the result's *cancelled qty*. Its own
  conservation (§8.5) is therefore `E + (Q − E) = Q`, exactly as if it had been
  cancelled by `cancel`.
- The **replacement** is a new order under the new id with quantity equal to its
  **leaves quantity**, `L = T − E`. Its trades, resting and killed quantities
  are reported against `L`, never against `T`. The quantity `E` was executed by
  the original and belongs to it; the replacement MUST NOT be able to trade it a
  second time.

A replace that raises `T` therefore creates new quantity (`L > Q − E`) and one
that lowers it destroys some (`L < Q − E`). Neither is a conservation violation:
every unit is accounted to exactly one of the two ids. The difference between
`Q − E` and `L` is not a separate field; it is fully determined by the two
reported quantities.

**Priority rules.** These are the reason the operation exists; a replace that
always lost priority would be a cancel and a submit with extra steps.

| Amendment                                        | Queue position | Re-enters matching? |
|--------------------------------------------------|----------------|---------------------|
| Quantity **decreased or unchanged**, price unchanged | **retained** | no                |
| Quantity **increased**                            | lost           | yes                 |
| Price change (any direction)                      | lost           | yes                 |

"Increased" and "decreased" compare the new total `T` against the original's
total `Q`, which is the same as comparing `L` against `Q − E`.

- The **priority-retaining** case replaces the original in its exact queue
  position with a live order of quantity `L`. It MUST NOT re-enter the matching
  algorithm, MUST NOT produce trades, and MUST NOT disturb the queue position of
  *any* other order. Reducing quantity cannot create a cross, so no match is
  possible. Its outcome is `Rested`, with resting quantity `L` and killed
  quantity zero.
- **An unchanged request is legal and retains priority.** A replace with the
  same price and `T = Q` changes nothing but the order's id. It is accepted
  rather than rejected because it is harmless, and rejecting it would need a
  rejection reason whose only purpose is to forbid a no-op.
- Every **priority-losing** case is defined as an **atomic cancel-then-submit**:
  the original is cancelled as above, and a GTC limit order of quantity `L` at
  the new price runs the complete §5 matching path. It may therefore cross,
  produce trades, fully fill, or rest at the back of its level's queue — with
  the full result shape of §4.1. Because the replacement is always GTC limit, its
  killed quantity is always zero and its outcome is never `Killed`; the field is
  kept so that the two result shapes match. Defining it this way, rather than
  as a bespoke path, means it inherits every v2 rule (conservation, invariants)
  with nothing new to specify.
- A price change that does not cross still loses priority. Priority attaches to
  a position in a specific level's queue; there is no position to keep.

**Priority retention MUST be reported in the result.** Without it the rule is
unobservable from outside and therefore untestable — the same argument §4.2 (v1)
makes for reporting cancelled quantity.

---

## 5. Matching algorithm — amends §5 (v1)

The loop of §5 (v1) is unchanged except for how a taker's remainder is disposed
of.

**Cross condition**, amended for order type:

```
incoming Market            crosses whenever an opposite-side order exists
incoming Buy  limit        crosses if  incoming.price >= best ask price
incoming Sell limit        crosses if  incoming.price <= best bid price
```

**Loop**, with the amended step marked:

1. Look at the best resting order on the opposite side.
2. If there is none, or the prices no longer cross → stop.
3. Trade `min(taker remaining, maker remaining)` at the **maker's** price.
4. Decrement both, report the trade, remove the maker if filled, otherwise leave
   its queue position untouched.
5. If the taker still has quantity, repeat from 1.
6. **(amended)** When no further match is possible, dispose of any taker
   remainder per its time in force (§4.1): rest it (GTC limit only) or kill it.

Price-time priority MUST hold throughout, exactly as in v1.

---

## 6. Book maintenance — amends §6 (v1)

All v1 rules stand. One addition:

- The engine SHOULD expose the **live order count**, so the `MaxLiveOrders`
  bound of §3.3 is observable and its rejection testable.

It remains **additive**, under the full force of §6 (v1): it exists for tests
and diagnostics, deleting it MUST NOT change any matching behavior, and the
matching path MUST NOT route through it. Note in particular that the FOK scan
(§4.4) and the `MaxLiveOrders` check (§3.3) are *matching logic* and MUST reach
the book through its internals, not through the diagnostic accessors.

---

## 7. Validation — amends §7 (v1)

The error model of §7.1 (v1) is unchanged and applies in full: no exceptions,
boundary input rejected by value, internal invariants asserted, allocation
failure fatal. Every new operation and outcome in v2 obeys it.

Note which v2 conditions are **not** rejections, and why (§4.2, §4.4): an
unfillable FOK, an IOC that crosses nothing, and a market order against an empty
book are all *outcomes*. They are well-formed, accepted requests whose result
the market determined. Rejections remain reserved for requests the engine will
not accept at all.

### 7.1 Rejection reasons — amends §7.2 (v1)

In addition to v1's six, the engine MUST define and enforce:

| Reason                     | Condition                                                       |
|----------------------------|-----------------------------------------------------------------|
| invalid side               | The side is neither Buy nor Sell.                               |
| missing price              | A limit order carried no price.                                 |
| price on market order      | A market order carried a price.                                 |
| invalid order type/time in force | Market + GTC (§4.2), or a replacement that is not GTC limit (§4.5). |
| live order limit exceeded  | Accepting the submission would exceed `MaxLiveOrders` (§3.3). Submit only. |
| unknown original order     | Replace named an id that is not live (§4.5).                    |
| side change on replace     | Replace changed the order's side (§4.5).                        |
| amend below executed       | Replace's new total quantity ≤ quantity already executed (§4.5). |

The v1 reasons keep their meanings. `duplicate order id` now also covers a
replace whose *new* id is spent.

`invalid side` exists because every enumerated field of a request is untrusted
input, not only order type and time in force: once v4.3 replays a journal,
these values are decoded from bytes rather than produced by typed calls. An
engine that validates two enumerated fields and trusts the third has no
consistent boundary.

**Precedence.** §7.2 (v1) requires a defined order so that the reference model
(§12) can be compared rejection-for-rejection. v2 extends it; the full order is:

1. duplicate order id (including a replace's new id)
2. unknown original order *(replace only)*
3. invalid side
4. invalid order type/time in force
5. missing price / price on market order
6. invalid quantity
7. quantity out of range
8. invalid price
9. price out of range
10. side change on replace *(replace only)*
11. amend below executed *(replace only)*
12. live order limit exceeded *(submit only)*

The shape of v1's rule is preserved: identity and protocol faults outrank field
faults, and field faults outrank conditions that depend on engine state. `side
change on replace`, `amend below executed` and `live order limit exceeded` come
last precisely because they are state-dependent — each needs the original order
or the book — and a caller should learn that its *request* is malformed before
learning that the *book* could not take it. Side change in particular cannot
come earlier: comparing an invalid side against the original's would report a
side change for what is really a malformed field. `amend below executed` and
`live order limit exceeded` never compete: one applies only to replace, the
other only to submit (§3.3).

As in v1, **checking precedes claiming**: a rejected request spends no id, moves
no quantity, and leaves the book bit-for-bit unchanged.

### 7.2 Validation by construction — §7.3 (v1) unchanged

The rule applies to every new field. In particular, if the legal (order type,
price, TIF) combinations are enforced by the type system, then that construction
is the trust boundary, it MUST yield the rejection reason rather than assert, and
there MUST be exactly one conversion point from a raw caller request.

---

## 8. Invariants — amends §8 (v1)

Invariants 1–4 and 6 of §8 (v1) are unchanged. Invariant 5 is restated, and three
are added.

**5. Conservation (restated).** For each accepted order — every accepted
submission, and every replacement created by an accepted replace:

```
executed + resting + killed + cancelled  =  original quantity
```

where *executed* is summed from the reported trades, *resting* from the submit
or replace result (or inspection), *killed* from the submit or replace result
(§4.1, §4.5), and *cancelled* from the cancel result (§4.2 v1), or from the
replace result for the order that replace closed (§4.5). All four MUST be
observable from outside the engine. A rejected request moves no quantity at
all.

For a replacement, *original quantity* is its leaves quantity `L`, not the
request's new total `T` (§4.5). Under this rule conservation is checked per id,
with no cross-id term: the original closes as `E + (Q − E) = Q`, and the
replacement starts afresh from `L`.

**7. Killed quantity never rests.** An order with non-zero killed quantity is not
live: it is absent from inspection, cannot be cancelled, and cannot be replaced.

**8. FOK atomicity.** An unfillable FOK leaves the book bit-for-bit unchanged and
produces no trades.

**9. Amend priority.** A priority-retaining replace (§4.5) changes no other
order's queue position, leaves the replacement in the original's exact position,
and produces no trades. A priority-losing replace leaves the original absent
from the book and the replacement, if it rests, at the back of its level's
queue.

As in v1: every invariant on this list MUST be enforced by an assertion, covered
by a test, or both. One with neither is not a requirement.

---

## 9. Non-functional requirements — amends §9 (v1)

§9.1 (language, no floats, no exceptions, warning-clean, sanitizers), §9.2
(single-threaded), §9.4 (memory and ownership), §9.5 (separation of concerns)
and §9.6 (determinism) all stand unchanged and apply to every new operation.

One note on determinism, since v2 adds a new way to break it: the
fillable-quantity scan MUST visit the book in the same order matching does.

### 9.1 Complexity — amends §9.3 (v1)

v1's table stands. Added bounds, using v1's N (live orders), P (occupied levels),
K (orders consumed by a match), plus **K′** = orders the FOK scan must inspect:

| Operation                                | Required bound          |
|------------------------------------------|-------------------------|
| fillable-quantity scan (FOK)             | O(K′) + level lookup    |
| `MaxLiveOrders` check                    | O(1)                    |
| priority-retaining replace               | O(1) or O(log P)        |
| priority-losing replace                  | cancel bound + submit bound |
| live order count                         | O(1)                    |

**No operation may be O(N).** Two points carry weight:

- The FOK scan MUST stop as soon as the answer is known — either the order
  quantity has been covered, or the cross condition fails. Scanning the whole
  book to compute a total it does not need is an O(N) operation wearing a
  disguise, and it is a violation even though every functional test still passes.
- A priority-retaining replace MUST reach the resting order through the same
  id-indexed path as cancel. Walking the book to find it is the same failure
  §9.3 (v1) already names for cancel.

Constant-factor work — layout, allocation, branch behavior — remains **out of
scope** (§11). These are bounds on algorithmic shape only. §10 measures the
constant factors; it does not license changing them.

---

## 10. Performance measurement (new)

v2 must be able to answer "how long does an operation take?" with a number that
survives scrutiny. This section specifies the measurement, not any optimization.

**The harness MUST:**

- Measure **per-operation latency** for `submit`, `cancel` and `replace`
  separately. Aggregate throughput is not a substitute: it hides exactly the
  behavior that matters.
- Report the **distribution** — at minimum **p50, p99, p99.9 and max**. A mean
  MAY be reported alongside but MUST NOT be the headline: latency distributions
  here are long-tailed, and a mean describes none of the calls actually made.
- Avoid **coordinated omission**. If each operation is timed from the moment the
  previous one returned, a slow operation delays the next start and its cost is
  never recorded — the tail silently disappears. Latency MUST be measured
  against an *intended* schedule, so that time spent waiting to issue an
  operation is attributed to that operation.
- Drive the engine from a **synthetic order-flow generator** with a **fixed,
  recorded seed** (as §11 v1 already requires of the property tests), a
  **documented operation mix** (crossing / non-crossing submits, cancels,
  replaces, order types), and a documented **warmup** that brings the book to a
  stated depth before measurement begins.
- Record a **committed baseline** in the repository, stating machine, OS,
  compiler, version and build flags alongside the numbers. A latency figure
  without its build configuration is not a measurement.
- Be **additive**, in the sense of §6 (v1): measurement MUST NOT change engine
  behavior, and removing the harness MUST leave the engine identical. In
  particular the engine MUST NOT acquire timing calls on its hot path.

**The harness SHOULD:**

- Support repeating a scenario to report **run-to-run variance**, so a later
  change can be told apart from noise.
- Report the operation mix actually executed, so a baseline can be reproduced.

**The harness MUST NOT:**

- Gate CI on absolute latency. Shared CI runners are too noisy for a threshold
  to mean anything; a red build that reflects a busy neighbor teaches the team
  to ignore red builds. Benchmarks are run and compared deliberately.
- Motivate any change to the engine within v2 (§1). The baseline's value is that
  it describes the engine as v2's functional work left it, before any
  constant-factor work — the starting point every v3 change is measured from.

---

## 11. Out of scope for v2

Deferred, with the version each is expected in:

**v3 — mechanical sympathy.** Allocation strategy, cache-conscious layout,
intrusive or arena-backed storage, alternative index and price-ladder
structures, and any other constant-factor work. v2 fixes algorithmic complexity
(§9.1) and measures the constants (§10); changing them is v3's entire job.
v3 SHOULD make "no allocation on the hot path" a tested property rather than a
claim — for example by counting allocations during steady-state matching.

Expected shape, so that v3 starts with its known hazards named:

- **One change per increment** (v3.1, v3.2, …), each measured against the v2
  baseline and against the noise floor before the next begins. Two changes
  measured together cannot be attributed.
- **Each increment records a short results note**: the prediction made before
  measuring, the measurement, and the explanation of any gap. A change that
  produces no gain is a valid result and is recorded, not discarded — provided
  the workload was designed to expose the effect (deep queues and wide price
  dispersion, not a book that fits in L1).
- **A flat price ladder is a design problem, not a substitution.** An array
  indexed directly by price cannot span `MaxPrice` (§3.3 v1, about 2³¹). The
  ladder needs a window around the touch that re-centres as the market moves,
  and a defined fallback for orders priced outside it — with the window's size,
  the re-centring cost and the fallback's complexity all argued against §9.3
  (v1). It is the hardest v3 change and SHOULD come last.

**v4 — concurrency and systems.** Split into increments, in priority order:

- **v4.1 — matching thread and SPSC queues.** A single-writer matching thread
  fed and drained by lock-free single-producer/single-consumer ring buffers,
  with producer and consumer state on separate cache lines to avoid false
  sharing. Two requirements make this increment teach what it exists to teach:
  - x86 orders memory more strongly than the C++ memory model requires, so an
    incorrect acquire/release pairing often works on x86 hardware. Correctness
    MUST therefore be established by ThreadSanitizer and by a written argument
    for every memory ordering used — not by tests passing.
  - The harness of §10 MUST be extended to measure across the thread boundary:
    latency now includes queueing, and timestamps are compared between cores.
    This is part of v4.1's scope, not a follow-up.
- **v4.2 — market-data publisher.** Trades and book updates with sequence
  numbers, depth snapshots, incremental updates, and a seqlock-published top of
  book.
- **v4.3 — journaling and recovery.** Because the engine is deterministic
  (§8.6, §9.6 v1), recovery MAY be defined as replaying a journal of accepted
  inputs; snapshots bound the replay length. Persistence and the I/O path
  belong here.
- **v4.4 (or immediately after v4) — multiple instruments.** One book per
  instrument, with a defined assignment of books to matching threads. Promoted
  from v5 because it extends v4.1's threading model rather than adding venue
  rules.

v4.1 is the core of v4; v4.2 onward MAY be trimmed if time is short.

**v5 or later — venue rules (optional).** Participant identity and self-trade
prevention (below), tick-size and lot-size validation, price bands and
limit-up/limit-down, maximum order value, the session state machine (pre-open,
auctions, halts, close) and the id reclamation it would enable (§3.2 v1),
risk/margin/position limits, fees and settlement.

**Not currently planned.** Stop and stop-limit orders (they require a trigger
mechanism and a last-traded-price concept — a subsystem, not an order type),
iceberg/hidden orders (they require refresh-priority rules), and any wire
protocol or networking.

### 11.1 Self-trade prevention — design notes for v5

STP was scoped for v2 and deferred to keep v2 focused on the order lifecycle and
measurement. The decisions reached are recorded here so v5 starts from them
rather than from scratch.

- **Participant identity.** Every order carries an opaque participant id — no
  registry, no validation, so no "unknown participant" rejection. It MUST NOT
  influence matching except through STP, and in particular never price-time
  priority. It MUST NOT be a pointer or anything else that varies between runs
  (§9.6 v1).
- **Not in the trade record.** Trades are the raw material of a market-data feed
  (v4), and participant identity is private; tests reach it through inspection
  instead.
- **Where the check sits.** At each would-be match, after price-time priority
  selects the maker and before any trade is produced — per maker, since a taker
  can collide partway through a multi-maker walk.
- **Policies,** selectable per engine instance, *cancel newest* the default:
  - *Cancel newest* — the taker stops; its remainder is killed with a new kill
    reason, *self-trade prevention*; earlier trades stand; the maker is
    untouched. The taker does not skip past its own order to reach liquidity
    behind it, since that would violate price-time priority.
  - *Cancel oldest* — the maker is removed (level removed if emptied, no other
    queue position disturbed), its remainder accounted as cancelled, and the
    taker continues with the next maker.
- **FOK.** The fillable-quantity scan MUST apply the same policy as matching
  (§4.4), or a FOK can pass the scan on quantity it is then forbidden to trade.
  This is the subtlest consequence of adding STP.
- **Accounting gap to close.** Under *cancel oldest*, a submit cancels quantity
  belonging to *other* orders. For conservation (§8.5) to stay checkable, the
  submit and replace results MUST then report each maker removed, with its id
  and cancelled quantity. The v2 result shape has no room for this; v5 must add
  it.
- **New invariant.** No reported trade has maker participant == taker
  participant, under either policy.

---

## 12. Acceptance criteria

v2 is done when the following are implemented and covered by automated tests
(one file per behavior domain, per v1's convention), passing clean under the
sanitizers of §9.1 (v1) with assertions live.

**Time in force:**
- IOC crossing nothing: zero trades, `Killed`, killed quantity = original, book
  unchanged, id spent.
- IOC partially fills: trades reported, remainder killed not rested, absent from
  the book, cancelling it rejected.
- IOC fully fills: indistinguishable in outcome from a GTC full fill.
- FOK with fillable quantity below order quantity: no trades, book bit-for-bit
  unchanged, `Killed` / *unfillable*, id spent.
- FOK with exactly sufficient liquidity: fully fills (the boundary case).
- FOK sweeping several makers and levels to fill.
- FOK whose limit price stops the scan before enough quantity is found, though
  enough exists at worse prices: killed, not filled.
- GTC behavior is byte-identical to v1 across the existing v1 suite.

**Market orders:**
- Market order sweeps multiple levels, trading at each maker's price.
- Market order larger than the book: fills what exists, remainder killed.
- Market order against an empty opposite side: zero trades, `Killed`, not a
  rejection, id spent.
- Market + GTC rejected; market carrying a price rejected; limit missing a price
  rejected.
- Market + FOK behaves all-or-nothing.
- Market + FOK against an empty opposite side: zero trades, `Killed` /
  *unfillable* (not *time in force*), book unchanged, id spent.

**Replace:**
- Quantity decrease at the same price retains queue position — verified by a
  subsequent match filling the amended order before a later order at that price.
- Unchanged price and quantity is accepted, retains queue position, and only
  the id changes.
- Quantity increase loses position: a later order at that price now fills first.
- Price change loses position and, if it crosses, produces trades.
- Replace that crosses on its new price fully fills and never rests.
- Leaves quantity: on a partially executed original, the replacement trades and
  rests at most `T − E`, never `T` — checked for a decrease, an increase, and a
  crossing price change.
- Conservation for both ids: the original's executed plus the reported
  cancelled quantity equals its original quantity; the replacement's executed,
  resting and killed quantities sum to its leaves quantity.
- Replace is atomic: every rejection leaves the book bit-for-bit unchanged and
  the original still live and still in its original queue position.
- Original id is not live afterwards: cancelling it is rejected; the new id can
  be cancelled.
- Replace of an unknown / filled / cancelled / already-replaced id rejected.
- Replace with a spent new id rejected as duplicate.
- Side change rejected; non-GTC replacement rejected; new total ≤ executed
  quantity rejected.

**Limits and validation:**
- `MaxLiveOrders` rejection is reachable and rejects; the book is unchanged.
- A fully filling taker is accepted when the book is at `MaxLiveOrders` (§3.3).
- A partially filling GTC taker is accepted when the book is at `MaxLiveOrders`.
- A replace of either priority kind is accepted when the book is at
  `MaxLiveOrders`.
- A side outside Buy/Sell is rejected as invalid side, on submit and on replace
  — on replace never as a side change.
- Precedence order of §7.1 is enforced, including a request violating several
  rules at once.
- Every rejection leaves the book bit-for-bit unchanged.

**Property-based / model-based testing — extends §11 (v1).** The existing
differential test MUST be extended, not replaced:

- The **reference model** learns every v2 behavior: TIF, market orders, and
  replace with its priority and leaves-quantity rules. It stays deliberately
  naive.
- The **generator** emits the new operations — biased to produce unfillable
  FOKs, crossing and non-crossing replaces, priority-retaining and
  priority-losing amendments, replaces of partially executed orders, and books
  near `MaxLiveOrders`, each with real frequency.
- Engine and model MUST agree on **trades, outcomes, kill reasons, killed,
  resting and cancelled quantities, priority retention, and rejections** — not
  trades alone.
- **All nine invariants of §8** are re-checked after every single operation.
- Runs from a fixed, recorded seed.

**Determinism (§8.6, §9.6 v1):** the existing replay test MUST cover sequences
containing every v2 operation.

**Measurement (§10):** a committed baseline exists, recording p50/p99/p99.9/max
for `submit`, `cancel` and `replace`, with machine and build configuration
stated, produced by a fixed-seed run whose operation mix is documented.
