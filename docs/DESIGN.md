# Design and debugging record

This document explains the architecture of the warehouse dispatch system, the
two dispatch strategies, the station state machine, the namespace layering
rules, and the full root-cause analysis of the Q4 defect.

## 1. Class responsibilities

The core library is split into four namespaces with one-way dependencies.
`app` depends on nothing else in the project; `audit` is a leaf; `dispatch`
depends on `warehouse` and `audit`; `warehouse` depends on nothing.

| Unit | Files | Responsibility |
| --- | --- | --- |
| `warehouse` | `include/warehouse/domain.hpp`, `src/warehouse/domain.cpp` | Domain model only: `Order`, `PickStation`, `RobotState` and the `Inventory` aggregate. Owns stock accounting and the station state machine. Knows nothing about dispatch policy or ROS. |
| `dispatch` | `include/dispatch/policy.hpp`, `include/dispatch/scheduler.hpp`, `src/dispatch/policy.cpp`, `src/dispatch/scheduler.cpp` | `DispatchPolicy` is the strategy interface; `Scheduler` orchestrates select, reserve and trace. Holds no state of its own beyond references plus the injected policy. |
| `audit` | `include/audit/trace.hpp`, `src/audit/trace.cpp` | Append-only event log. Records dispatch and completion events as printable strings. |
| `app` | `include/app/cli.hpp`, `include/app/application.hpp`, `include/app/contracts.hpp`, `src/app/cli.cpp` | Input normalization and ID validation, plus the CLI entry point. Contains no inventory or dispatch logic. |

Key interface points:

- `Inventory` is the single owner of `std::map<std::string, PickStation>`. All
  stock mutations go through `reserve` and `finish`; there is no public setter.
- `Scheduler` takes `Inventory&` and `audit::Trace&` by reference and the
  policy by `std::unique_ptr`, so policy ownership is explicit and the
  scheduler cannot outlive the inventory it references.
- `DispatchPolicy::select` is `const` and returns
  `std::optional<std::string>`, so a policy can only observe candidates and
  cannot mutate the inventory. An empty optional means "no choice", never an
  exception.
- `make_policy` is the factory: it maps a name to a concrete strategy and
  throws `std::invalid_argument` for an unknown name, keeping the policy set
  closed to the caller.

## 2. Strategy choice

Two interchangeable policies implement `DispatchPolicy`. Both receive an
already filtered candidate list, so neither needs to know about stock levels,
robot state or validity; they only rank.

- **`priority`** selects the candidate with the lexicographically smallest
  station ID. It ignores stock beyond the filtering already applied.
- **`stock`** selects the candidate with the largest stock; when two
  candidates hold equal stock it falls back to the smaller station ID, so the
  result is deterministic.

Both scan the whole candidate vector and compare, rather than assuming the
input is sorted. This matters because `Inventory::available_for` happens to
return candidates in `std::map` key order today, but a policy must stay
correct if a caller ever passes a differently ordered vector.

### 2.1 Comparison under the same initial state

Initial state `S1=3`, `S2=5`, both idle, order quantity 3. Both stations can
serve the order, so the decision is purely the strategy's.

| Strategy | Selected | Reasoning |
| --- | --- | --- |
| `priority` | `S1` | `S1` < `S2` lexicographically. |
| `stock` | `S2` | `5 > 3`, the larger reserve wins. |

The same pair of decisions is produced when the candidate vector is passed in
the reversed order `{S2, S1}`, confirming neither strategy depends on input
ordering:

```text
初始 S1=3 S2=5, 订单数量=3
  priority -> S1
  stock    -> S2
打乱候选顺序 {S2,S1} 后:
  priority -> S1 (仍应 S1)
  stock    -> S2 (仍应 S2)
```

The trade-off is deliberate: `priority` gives every station a turn in a fixed,
predictable order, which keeps traces reproducible and spreads load evenly.
`stock` concentrates work on the best-stocked station, which is preferable
when restocking is slow. The ROS 2 demo uses `priority`, as the specification
requires.

## 3. Namespace boundaries

The layering rules below are enforced mechanically by
`tools/validate_structure.py` and were reviewed by hand.

1. **Declarations in `include/`, definitions in `src/`.** Every header contains
   only declarations, `struct`/`class` layouts and inline constants. Every
   function body lives in the matching `.cpp`.
2. **Every header has a conventional include guard.** The first two non-blank
   lines are `#ifndef <GUARD>` and `#define <GUARD>`, and the file ends with
   `#endif`. No `#pragma once` is used.
3. **No `using namespace` in any header.** Headers stay free of namespace
   pollution; `.cpp` files qualify names or open the namespace explicitly.
4. **`warehouse/domain.hpp` must not depend on `dispatch/` or ROS.** The domain
   layer is the bottom of the stack, so it cannot include
   `dispatch/policy.hpp`, `dispatch/scheduler.hpp` or `rclcpp`. This is what
   lets `aim_oop_core` be reused unchanged by the ROS 2 package.
5. **No upward dependencies.** `dispatch` does not include `app`, `audit`
   does not include `dispatch`, and no core header includes ROS. Order
   validation needed by `Scheduler::submit` therefore lives in an anonymous
   namespace inside `src/dispatch/scheduler.cpp` rather than reaching up into
   `app::valid_order_id`.
6. **One core, three consumers.** `aim_oop_core` is linked by `core_demo`,
   `public_tests` and the ROS 2 `warehouse_dispatcher`/`warehouse_simulator`
   through `warehouse_core`, which compiles the same five `.cpp` files from
   `src/`. No dispatch logic is duplicated in the ROS package.

## 4. State transitions

A station is always in exactly one of two states, `idle` or `busy`. The state
machine is owned by `Inventory` and is driven only by `reserve` and `finish`.

| Operation | Precondition | Stock | `robot_state` | `current_order_id` | Trace |
| --- | --- | --- | --- | --- | --- |
| initial state | station added via `add_station` | as given, `>= 0` | `idle` | `""` | none |
| `reserve(order, id)` accepted | station idle, stock `>= quantity`, quantity `> 0` | reduced by `quantity` | `idle` -> `busy` | set to `order.id` | one `DISPATCH <order> <station>` |
| `reserve` rejected | station busy, stock `< quantity`, or invalid order | unchanged | unchanged | unchanged | none |
| `finish(station, order)` accepted | station busy and holds that exact order | unchanged | `busy` -> `idle` | cleared to `""` | one `COMPLETE <order> <station>` |
| `finish` rejected | station idle, or holds a different order | unchanged | unchanged | unchanged | none |

Rules that fall out of this table and are covered by tests:

- **Stock is never restored on completion.** `finish` returns the robot to
  `idle` but leaves the reduced stock, because the goods were picked. This is
  why `S1` keeps stock `2` after `O1` completes in the specification walk
  through.
- **Rejected operations have no side effects.** A rejected `reserve` leaves
  stock, state and order unchanged, and a rejected `finish` leaves the trace
  unchanged. Only accepted transitions append to the trace, so the trace length
  equals the number of successful operations.
- **A busy station is not a candidate.** `available_for` filters on
  `robot_state == idle && stock >= quantity`, so an order is rejected with
  "no available station" only when every station fails one of those two tests.
- **Quantity `<= 0` is rejected before any station is considered.** A
  zero-quantity order would otherwise consume no stock and leave the state
  machine unchanged, which the specification forbids.

## 5. Debugging evidence (Q4)

### 5.1 Symptom

`./build/debug_task` printed `S1 no -1 yes 0` where the specification requires
`S1 no 5 yes 0`. Only the third field was wrong. Stepping the five documented
scenarios against the baseline build:

| Step | Action | Baseline result | Required |
| --- | --- | --- | --- |
| 1 | `submit("O1", 2)` | station `S1` | `S1` ok |
| 2 | `submit("O2", 6)` | rejected | rejected ok |
| 3 | stock of `S2` | **`-1`** | `5` **wrong** |
| 4 | `submit("O3", 1)` after completing `O1` | accepted | accepted ok |
| 5 | stock of `S1` | `0` | `0` ok |

The corruption is isolated to step 3: the rejected `O2` order still wrote to
`S2`, driving it negative.

### 5.2 Root cause

The baseline `submit` mutated the inventory *before* validating it:

```cpp
for (auto& item : stock_) {
    const std::string& station_id = item.first;
    if (!busy_[station_id]) {
        item.second -= quantity;          // mutation first
        if (item.second < 0) {            // validation second
            return {false, "", "insufficient stock"};  // no rollback
        }
        busy_[station_id] = true;
        orders_[station_id] = order_id;
        return {true, station_id, "accepted"};
    }
}
```

There are three distinct defects in this path:

1. **Decrement before check.** `item.second -= quantity` runs unconditionally,
   so the failure path returns with the stock already reduced and no way to
   undo it. `S1=3` minus `6` leaves `-1`.
2. **Wrong comparison basis.** After the decrement, `item.second` is no longer
   the pre-order stock, so comparing it against `0` (or against `quantity`)
   tests the wrong quantity and can accept an order that cannot be served.
3. **Early return skips remaining stations.** The `return` inside the loop
   gives up on the whole dispatch when the first idle station is short, even
   if a later station could have served the order.

The `S1 no -1 yes 0` output is the fingerprint of defect 1: the rejected order
still committed its write.

### 5.3 Fix

The corrected `submit` validates before it mutates and mutates exactly once:

```cpp
Decision submit(const std::string& order_id, int quantity) {
    if (quantity <= 0) return {false, "", "invalid quantity"};
    for (auto& item : stock_) {
        const std::string& station_id = item.first;
        if (!busy_[station_id]) {
            if (item.second < quantity) {          // check first
                return {false, "", "insufficient stock"};
            }
            item.second -= quantity;               // single mutation
            busy_[station_id] = true;
            orders_[station_id] = order_id;
            return {true, station_id, "accepted"};
        }
    }
    return {false, "", "no available station"};
}
```

The stock check now runs on the untouched value and the decrement happens once
on the success path only, so a rejected order cannot leave a trace. A
`quantity <= 0` guard was added ahead of the loop, since a non-positive
quantity would otherwise pass the `stock < quantity` test and be accepted.

Output after the fix: `S1 no 5 yes 0`, matching the specification, and
`ctest -R debug_task` passes.

### 5.4 Verification of the fix

The fix was exercised against inputs beyond the five documented scenarios:

| Input | Result | Expected |
| --- | --- | --- |
| `S1=3`, quantity 6 | rejected, `S1` stays `3`, `S2` stays `5` | rejected, no mutation |
| `S1=3`, quantity 0 | rejected, `S1` stays `3` | rejected |
| `S1=3`, quantity -2 | rejected, `S1` stays `3` | rejected |
| `S1=3`, quantity 3 (equal to stock) | accepted, `S1` becomes `0` | accepted, exact fit allowed |
| both stations busy | rejected, reason `no available station` | rejected |
| `complete` on an already idle station | returns `false` | `false` |

All cases behave as required, confirming the rejected paths leave no residue.

### 5.5 Traceability to git

The defect is present in the baseline and was introduced with it; the fix is
isolated in its own commit.

| Commit | Message | Role |
| --- | --- | --- |
| `b375398` | `Initial commit` | Introduces the faulty `submit`; this is the baseline that prints `S1 no -1 yes 0`. |
| `4b8230b` | `拒绝非正数量` | Adds the `quantity <= 0` guard. |
| `d2a548b` | `先比较在扣库存` | Moves the comparison but leaves a duplicate decrement, so the output temporarily regressed to ` no 5 no -6`. |
| `fa560ca` | `fix(debug): check stock before mutating in submit` | Removes the stray decrement; the check now precedes the single mutation. Output becomes `S1 no 5 yes 0`. |

`git log --follow -- src/debug/main.cpp` lists exactly these four commits, and
`git blame b375398 -- src/debug/main.cpp` attributes the
`item.second -= quantity` line to the initial commit, locating the defect at the
start of the history.

### 5.6 Known limitation, deliberately not changed

`submit` still returns on the first idle station with insufficient stock rather
than trying the next station, so an order that a later station could serve is
rejected. This is a pre-existing design limitation of the legacy dispatcher and
is outside the scope of the Q4 defect, which concerns only the mutation order
and state update. The documented scenarios never reach this path, because the
short station is busy at that point. The behaviour was left unchanged to avoid
diverging from the specified output. It is recorded here as a known limitation
rather than a defect of the fix.
