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

---

## 3. Data contracts

These are interface contracts (what crosses the engine's boundary). Internal
representation is the engineer's choice, subject to the constraints noted.

### 3.1 Order submission input

A submission MUST carry:

| Field      | Meaning                                                        |
|------------|----------------------------------------------------------------|
| order id   | Client-supplied identifier, unique across all live orders.     |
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
- The order id MUST uniquely identify a live order. How ids are represented is
  the engineer's choice.

### 3.2 Trade output

Each trade the engine reports MUST identify:

| Field           | Meaning                                                  |
|-----------------|----------------------------------------------------------|
| maker order id  | The resting order that was matched.                      |
| taker order id  | The incoming aggressor order.                            |
| price           | The execution price (see §5 — always the maker's price). |
| quantity        | The matched quantity.                                    |

A trade MAY additionally carry its own trade id, a sequence number, or the
aggressor side if the engineer finds them useful; none are required by v1.

---

## 4. Operations

The engine MUST expose at least these two operations. Signatures shown are
conceptual — adapt naming/shape to your language idiom.

### 4.1 Submit order

`submit(order) -> { trades produced, resting outcome } | rejection`

1. Validate the request (§7). On failure, reject it and leave the book
   unchanged.
2. Otherwise run the matching algorithm (§5).
3. Report every trade produced, in the order they occurred.
4. Any unfilled remainder rests in the book on its own side, at its price, at
   the back of that price level's FIFO queue.

An order that crosses the book on entry MAY produce zero, one, or many trades
(walking multiple resting orders and/or price levels) before any remainder
rests.

### 4.2 Cancel order

`cancel(order id) -> ok | rejection`

- Removes the identified resting order from the book entirely.
- MUST reject if the id refers to no live order — i.e. it was never submitted,
  already fully filled, or already cancelled.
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
  state — at minimum best bid price, best ask price, and the FIFO contents of a
  given price level. These are diagnostic; the matching loop MUST NOT depend on
  them.

---

## 7. Validation and error handling

The engine distinguishes **untrusted boundary input** from **internal
invariants**, and MUST handle them by different mechanisms:

- **Boundary input** (a caller's submit/cancel request) is validated and, on
  failure, **rejected via an explicit, inspectable error result**. Invalid input
  MUST NOT throw an exception across the API, MUST NOT abort the process, and
  MUST NOT trigger undefined behavior. The set of error reasons is part of the
  contract.
- **Internal invariants** (facts that hold only if the engine's own code is
  correct — e.g. never reducing a resting quantity below zero) are **not** error
  results. A violated internal invariant is a bug and SHOULD fail fast rather
  than be silently tolerated. The mechanism (assertion strategy) is the
  engineer's choice.

**Rejection reasons the engine MUST define and enforce:**

| Reason              | Condition                                                        |
|---------------------|------------------------------------------------------------------|
| invalid quantity    | Submitted quantity is not strictly positive.                     |
| invalid price       | Submitted price is not strictly positive.                        |
| duplicate order id  | Submitted id already belongs to a live resting order.            |
| unknown order (cancel) | Cancel targets an id with no live order (never seen, filled, or already cancelled). |

Note: if the engineer makes price a type that *cannot* represent a non-positive
value, "invalid price" becomes unreachable at this layer — that is an acceptable
way to satisfy the requirement, but then don't also keep a dead runtime check
for it. Enforce each rule exactly once, in one place.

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
5. **Conservation:** for each order, executed quantity + remaining (or
   cancelled) quantity equals its original quantity — no quantity is created or
   lost.
6. **Determinism:** the same sequence of operations always produces the same
   trades and the same resulting book.

---

## 9. Technical constraints (this project)

- Implemented in **modern C++** (C++20 or later).
- **No floating-point** for price, quantity, or any monetary value.
- **Separation of concerns:** the order book's *state* (levels, ordering, level
  cleanup) MUST be testable independently of the *matching logic*, and the
  matching logic MUST be testable against a known book state. A different
  matching policy should be replaceable without rewriting the book. (This is a
  structural requirement; the exact module boundaries are the engineer's.)
- **v1 is single-threaded.** No concurrency is required; do not add it.
- The engine MUST NOT leak or corrupt memory; it MUST run clean under
  AddressSanitizer and UndefinedBehaviorSanitizer.

---

## 10. Explicitly out of scope for v1

Deferred to v2+ (each a reasonable future increment):

- Order types beyond resting limit orders: **market**, **IOC/FOK**, **GTD**,
  **stop / stop-limit**, iceberg/hidden.
- **Cancel/replace (amend)** of a live order.
- **Multiple instruments** / a book registry.
- **Persistence & recovery**, journaling, snapshots.
- **Networking / FIX** or any wire protocol; the engine is an in-process library.
- A **market-data feed** beyond the trades returned from `submit`.
- **Wall-clock timestamps** and any real-time clock dependency (FIFO ordering
  needs none).
- **Self-trade prevention.**
- **Risk / margin / position limits**, fees, settlement.

---

## 11. Acceptance criteria

v1 is done when the following are implemented and covered by automated tests
(organized one file per behavior domain), passing clean under the sanitizers of
§9:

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

**Cancel:**
- Cancel a resting order removes it; it no longer matches or appears in the book.
- Cancel preserves other orders' queue positions.
- Cancel of an unknown / already-filled / already-cancelled id is rejected.

**Validation:**
- Non-positive quantity rejected; non-positive price rejected (or unrepresentable
  by construction, per §7); duplicate live id rejected.

**Invariants (§8):** covered by assertions and/or tests across the scenarios
above — in particular, the book is never left crossed and quantity is conserved.
